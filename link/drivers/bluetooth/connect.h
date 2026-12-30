// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/connect.h
 * The factories of the Bluetooth driver, peripheral role (api.md sections 1.4 and 7.1):
 * connect starts the stack and advertises and owns the stack, so closing the conn stops
 * it; use borrows a stack that the application registered Link's service in
 * (tpp_link_bluetooth_register) before it started it, and never stops it, its advertising
 * or its connection. Both fill a tpp_link_conn, the same type for every transport. The
 * facts stated are BOUNDARIES, INTEGRITY, ORDERED and RELIABLE (no framing, no CRC); the
 * unit size is min(ATT_MTU - 3, max_unit, TPP_BT_PORT_MAX_UNIT), at least 20, every
 * connection starts at 20, and a change is reported at once. The transport is up when the
 * central enabled the notifications and the stack reported it, down at a disconnect, at
 * notifications disabled, at a failed notification and at a lost record. A full hand-over
 * queue never drops a record silently (spec.md section 4.1), and the two factories answer
 * it differently, by a decision of the lead of the platform work: with connect the
 * binding reports DOWN and asks the port to disconnect, so the central reconnects; with
 * use it never ends the connection: it reports DOWN and, when it has read the queue and
 * the subscription still stands, UP again, so that Link starts a new session with a new
 * nonce and the central's Link follows (any other failure leaves use down until the
 * central subscribes again). The nonce source is config->nonce, or the board's
 * (TPP_BOARD_NONCE). With the stub port (stub.c) both factories answer UNSUPPORTED and
 * leave nothing behind.
 * @ingroup link_bluetooth */
#ifndef TPP_LINK_BLUETOOTH_CONNECT_H_
#define TPP_LINK_BLUETOOTH_CONNECT_H_

#include <stdint.h>

#include "link/drivers/bluetooth/port.h"
#include "link/drivers/conn/conn.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The bytes that a binding keeps for itself in its memory, before the record buffer and
 * the queue; the C++ Memory counts with it. */
#define TPP_LINK_BLUETOOTH_STATE_BYTES 336u
/** The largest unit size that max_unit may name (ATT_MTU 517 less 3). */
#define TPP_LINK_BLUETOOTH_MAX_UNIT 514u
/** The unit size when max_unit is 0 (as runtime-kotlin). */
#define TPP_LINK_BLUETOOTH_DEFAULT_UNIT 244u
/** The longest name of connect, in bytes. */
#define TPP_LINK_BLUETOOTH_NAME_MAX 29u

/** What the application chooses for Bluetooth. NULL options are the defaults. Write
 * TPP_LINK_HEAD(tpp_link_bluetooth_options) first. */
typedef struct tpp_link_bluetooth_options {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< sizeof and TPP_LINK_ABI_VERSION, written by the caller */ /** @} */
    /// the largest unit, 20..514, 0 = 244; connect makes the port offer the ATT MTU
    /// max_unit + 3 (tpp_bt_sink_max_unit). TPP_BT_PORT_MAX_UNIT, if smaller, counts
    uint32_t max_unit;
    /// a power of two, 2..64, 0 = 8; a slot holds a record of 8 + max_unit bytes at most
    uint32_t queue_slots;
    /// non-zero: an encrypted link is required (register and connect; use ignores it)
    uint32_t encrypted;
    /// NULL, or receives the stack's own code (tpp_bt_port_error) when the result is IO
    int *os_error;
} tpp_link_bluetooth_options;

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_bluetooth_options) == 32,
                       "bluetooth options are 32 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_bluetooth_options) == 24,
                       "bluetooth options are 24 bytes on 32 bits");
#endif

/**
 * Bytes of caller memory a factory needs: the link (tpp_link_conn_memory_size), then the
 binding: its state with the signal, the record being read and
 * the queue. 0 if config or options are invalid. Align the memory to TPP_LINK_ALIGN. The
 memory belongs to the conn until it is closed.
 @param config the configuration @param options the options @return the bytes, or 0 when
 the configuration or the options are invalid */
uint32_t tpp_link_bluetooth_memory_size(const tpp_link_config *config,
                                        const tpp_link_bluetooth_options *options);

/**
 * Bytes of the binding alone (the part of tpp_link_bluetooth_memory_size beyond the
 link's), for the C++ layer. 0 if options are invalid.
 @param options the options @return the bytes, or 0 when the options are invalid */
uint32_t tpp_link_bluetooth_binding_size(const tpp_link_bluetooth_options *options);

/**
 * Adds Link's service to the stack's table (tpp_bt_port_register with
 options->encrypted), before the stack runs; for use. Connect does it itself.
 * OK; ABI_MISMATCH; IO (options->os_error gets the stack's code); BAD_STATE (another
 encrypted); UNSUPPORTED (no stack).
 @param stack the port of the stack @param options the options @return TPP_LINK_OK, or an
 error code as above */
int32_t tpp_link_bluetooth_register(tpp_bt_port *stack,
                                    const tpp_link_bluetooth_options *options);

/**
 * Registers the service, starts the stack, advertises under name (1..29 bytes) and joins
 the transport to a link in memory. The conn owns the stack:
 * closing it offers the CLOSE once, then stops the stack. OK; INVALID_ARGUMENT (null,
 name, queue_slots, bad configuration, memory not aligned);
 * ABI_MISMATCH; BUFFER_TOO_SMALL (memory_len below tpp_link_bluetooth_memory_size);
 UNSUPPORTED (a config->mtu above the unit size, a max_unit outside
 * 20..514, no stack); IO (the stack refused: options->os_error gets its code). On any
 failure nothing stays started and conn is zeroed.
 @param conn receives the connection @param name the name to advertise, 1 to 29 bytes
 @param options the options @param config the configuration @param memory the caller
 memory, tpp_link_bluetooth_memory_size bytes @param memory_len the bytes at memory
 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_bluetooth_connect(tpp_link_conn *conn, const char *name,
                                   const tpp_link_bluetooth_options *options,
                                   const tpp_link_config *config, void *memory,
                                   uint32_t memory_len);

/**
 * As connect, over a stack that the application registered the service in
 (tpp_link_bluetooth_register) and started itself: the conn binds to it and
 * never stops it, its advertising or its connection; closing the conn offers the CLOSE
 once and unbinds. As connect, and BAD_STATE for a stack that
 * was not registered or is bound to another conn.
 @param conn receives the connection @param stack the port of a stack the application
 started @param options the options @param config the configuration @param memory the
 caller memory, tpp_link_bluetooth_memory_size bytes @param memory_len the bytes at memory
 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_bluetooth_use(tpp_link_conn *conn, tpp_bt_port *stack,
                               const tpp_link_bluetooth_options *options,
                               const tpp_link_config *config, void *memory,
                               uint32_t memory_len);

/**
 * The transport half of the factories, for the C++ ones (see tpp_link_udp_attach): stack
 non-NULL: use it; NULL: connect under name. memory (aligned
 * to 8, memory_len at least tpp_link_bluetooth_binding_size) holds the binding. Fills the
 slot, the operations, the hooks and the close of conn, and
 * does not touch the link. The same results; on failure conn is as it was.
 @param conn the conn that tpp_link_conn_begin made @param stack the port of the stack, or
 NULL to connect @param name the name to advertise when stack is NULL @param options the
 options @param memory the memory of the binding @param memory_len its bytes @return the
 transport half of the factories, for the C++ ones (see tpp_link_udp_attach) */
int32_t tpp_link_bluetooth_attach(tpp_link_conn *conn, tpp_bt_port *stack,
                                  const char *name,
                                  const tpp_link_bluetooth_options *options, void *memory,
                                  uint32_t memory_len);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_BLUETOOTH_CONNECT_H_ */
