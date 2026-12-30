// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/port.h
 * The port of the Bluetooth driver (api.md section 7.1): what the portable binding of
 * link/drivers/bluetooth asks of a Bluetooth stack in the role of a peripheral (spec.md
 * section 4.6), and what a stack's callbacks hand to the binding. One source per stack
 * (NimBLE, BTstack, Zephyr) implements the functions below; a build without a stack links
 * stub.c, which makes every function UNSUPPORTED, so the same application source builds
 * on a computer. A port is the singleton of its stack: it has no table of function
 * pointers, and the tpp_bt_port a caller gives is only the place where the port keeps its
 * state (TPP_BT_PORT_BYTES).
 *
 * The callbacks of a stack run on the stack's own tasks, threads or interrupts. They call
 * no Link function: they call tpp_bt_post, which puts a record into the hand-over queue
 * of the binding and wakes the application's task. A port whose callbacks run in an
 * interrupt defines TPP_BT_PORT_IN_ISR (before this header or on the command line); post
 * then wakes with tpp_os_signal_wake_from_isr.
 * @ingroup link_bluetooth */
#ifndef TPP_LINK_DRIVERS_BLUETOOTH_PORT_H_
#define TPP_LINK_DRIVERS_BLUETOOTH_PORT_H_

#include <stdint.h>

#include "tpp/link/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The state of a port, in bytes. */
#define TPP_BT_PORT_BYTES 64u

/**
 * The most bytes the stack can carry in one write or one notification: at most 514
 * (ATT_MTU 517 less the 3 bytes of the header), at least 20. The port's build defines it
 * (a compiler flag or its header, before this one); the default is 514. The unit size of
 * a connection is min(ATT_MTU - 3, max_unit, TPP_BT_PORT_MAX_UNIT), at least 20.
 * tpp_bt_post copies a record into the queue in two parts (the 8-byte header, then the
 * bytes), so it needs no buffer of this size on the caller's stack.
 */
#ifndef TPP_BT_PORT_MAX_UNIT
#define TPP_BT_PORT_MAX_UNIT 514u
#endif
TPP_LINK_STATIC_ASSERT(TPP_BT_PORT_MAX_UNIT >= 20u && TPP_BT_PORT_MAX_UNIT <= 514u,
                       "TPP_BT_PORT_MAX_UNIT is 20..514");

/** Record kind: a central connected. The port counts connections; the count (modulo 256)
 * is the generation of every record of the connection. */
#define TPP_BT_CONNECTED 1
/** Record kind: the connection ended. value: the stack's reason. */
#define TPP_BT_DISCONNECTED 2
/** Record kind: the central changed the subscription of "from device". value 1:
 * notifications enabled (and, with encryption required, the link is encrypted); 0:
 * disabled. */
#define TPP_BT_SUBSCRIBED 3
/** Record kind: the ATT MTU of the connection is now value. */
#define TPP_BT_MTU 4
/** Record kind: one write to "to device", as received: len bytes follow the header. */
#define TPP_BT_WRITE 5
/** Record kind: the report of the notification that tpp_bt_port_notify started: value 0
 * the stack took it; TPP_LINK_E_WOULD_BLOCK not now, offer it again; else a failure (its
 * code). */
#define TPP_BT_NOTIFIED 6

/** The header of a record in the hand-over queue (8 bytes, then len bytes). */
typedef struct tpp_bt_record {
    /** @{ */ uint8_t kind, generation;
    /**< TPP_BT_*, and the generation of the connection (the one of its CONNECTED) */ /** @} */
    uint16_t len;  /**< bytes that follow: TPP_BT_WRITE only, else 0 */
    int32_t value; /**< see the kinds */
} tpp_bt_record;

TPP_LINK_STATIC_ASSERT(sizeof(tpp_bt_record) == 8, "a record header is 8 bytes");

/** The queue and the signal of one binding, given to the port by tpp_bt_port_bind; opaque
 * to the port. */
typedef struct tpp_bt_sink tpp_bt_sink;

/**
 * Hands a record to the binding; any task, any thread, several at once, never blocks, and
 no Link function is called. The record is
 * dropped, with the answer OK, when its generation is not the one of the latest CONNECTED
 posted (a late NOTIFIED of an old connection).
 * A WRITE longer than the binding keeps is posted with its true len and the first bytes
 only: the binding ends such a connection.
 * WOULD_BLOCK when the queue was full (spec.md section 4.1: nothing is dropped silently):
 post sets a sticky flag, refuses every further
 * record, and still wakes the application's task; when the binding has read what was
 queued before, it reports the transport down, and
 * (Connect) asks the port to end the connection. INVALID_ARGUMENT for a null sink, an
 unknown kind or bytes that are NULL with a len.
 @param sink the sink of the binding @param kind the TPP_BT_* kind of the record
 @param generation the generation of the connection @param value the value of the record
 @param bytes the bytes of the record, or NULL @param len their length @return 1 or 0, as
 above
 */
int32_t tpp_bt_post(tpp_bt_sink *sink, uint8_t kind, uint8_t generation, int32_t value,
                    const uint8_t *bytes, uint16_t len);

/** The service of Link (spec.md section 4.6), for the table that the port registers. */
#define TPP_BT_UUID_SERVICE "E4112112-D52A-4AB3-9147-E635778DED59"
/** The characteristic "to device" (spec.md section 4.6): Write Without Response; the
 * central writes exactly one unit per write. */
#define TPP_BT_UUID_TO_DEVICE "F3925508-CCE0-4D66-94C5-053AB5B0AA8B"
/** The characteristic "from device" (spec.md section 4.6): Notify; one unit per
 * notification; its CCCD is what the central writes to subscribe. */
#define TPP_BT_UUID_FROM_DEVICE "491670C2-B484-46EC-A10E-B152F4391578"

/**
 * The largest unit the binding wants (options.max_unit, within TPP_BT_PORT_MAX_UNIT);
 valid after tpp_bt_port_bind. A port that starts the stack (connect)
 * offers the central the ATT MTU this + 3 (NimBLE: ble_att_set_preferred_mtu), so that
 both ends compute the same unit size: a write longer than the unit
 * size ends the connection. 0 for a NULL sink.
 @param sink the sink of the binding @return the largest unit the binding wants
 (options.max_unit, within TPP_BT_PORT_MAX_UNIT) */
uint32_t tpp_bt_sink_max_unit(const tpp_bt_sink *sink);

/** The state of a port: caller storage (the binding keeps it in its memory), aligned for
 * a 64-bit integer or a pointer. */
typedef union tpp_bt_port {
    uint64_t align_;                  /**< only for the alignment */
    void *align_ptr_;                 /**< only for the alignment */
    uint8_t bytes[TPP_BT_PORT_BYTES]; /**< the port's state */
} tpp_bt_port;

/**
 * Adds Link's service (spec.md section 4.6) to the stack's attribute table, before the
 stack runs. Once: a second call with the same
 * encrypted answers OK and changes nothing, with another one BAD_STATE. encrypted
 non-zero: both characteristics and the CCCD require
 * an encrypted link, so the subscription comes only after encryption. OK, IO (the stack
 refused: tpp_bt_port_error gives its code),
 * BAD_STATE, UNSUPPORTED (the stub).
 @param port the port of the stack @param encrypted non-zero to require an encrypted link
 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_bt_port_register(tpp_bt_port *port, uint32_t encrypted);

/**
 * Makes sink the one that the callbacks post to; NULL unbinds, and returns when no
 callback can post any more. When a central is already
 * connected, the port first posts its CONNECTED, MTU and SUBSCRIBED records. OK;
 BAD_STATE when the service was not registered or the
 * stack is bound already (one binding per stack); UNSUPPORTED (the stub, also for NULL).
 Unbinding otherwise always answers OK.
 @param port the port of the stack @param sink the sink to post to, or NULL to unbind
 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_bt_port_bind(tpp_bt_port *port, tpp_bt_sink *sink);

/**
 * Connect only: starts the stack and advertises (connectable, the service UUID in the
 advertising data, name of 1..29 bytes in the scan
 * response; name is valid during the call only, so the port copies it), and advertises
 again whenever the connection ends. OK, IO (tpp_bt_port_error gives the stack's code),
 UNSUPPORTED.
 @param port the port of the stack @param name the name to advertise, 1 to 29 bytes
 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_bt_port_start(tpp_bt_port *port, const char *name);

/** Connect only: stops advertising, disconnects (DISCONNECTED is posted while a sink is
 * bound) and stops the stack. Harmless twice or before start. @param port the port of the
 * stack */
void tpp_bt_port_stop(tpp_bt_port *port);

/**
 * Starts one notification of "from device" with unit (len at most the unit size of the
 connection); application task, never blocks, and the
 * port copies or uses unit only during the call. OK: the stack accepted the work, and
 exactly one TPP_BT_NOTIFIED record follows (before or
 * after the return) unless the connection ends first; the port waits for no buffer: one
 it cannot get is NOTIFIED(WOULD_BLOCK). An error
 * (BAD_STATE: no connection or no subscription; INVALID_ARGUMENT: a bad length) means
 nothing follows.
 @param port the port of the stack @param unit the unit to send @param len the bytes at
 unit @return TPP_LINK_OK, or an error code as above */
int32_t tpp_bt_port_notify(tpp_bt_port *port, const uint8_t *unit, uint32_t len);

/** Connect only: ends the connection; DISCONNECTED follows. OK, or BAD_STATE when there
 * is none (nothing follows). @param port the port of the stack @return TPP_LINK_OK, or an
 * error code as above */
int32_t tpp_bt_port_disconnect(tpp_bt_port *port);

/** The stack's own code of the latest IO failure of register or start, 0 when there was
 * none; it fills options.os_error (api.md 7.1 names no function for it). @param port the
 * port of the stack @return the stack's own code, 0 when there was no failure */
int32_t tpp_bt_port_error(const tpp_bt_port *port);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_BLUETOOTH_PORT_H_ */
