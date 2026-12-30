// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/can.h
 * The CAN driver (spec.md section 4.8, api.md section 7.4): one link between two nodes of
 * one CAN bus over a CAN port (link/platforms/stacks/can/can.h). Connect opens the port
 * by name and owns it; Use borrows a port the caller opened. The unit is one packet and
 * its CRC trailer, one ISO-TP message; the facts are BOUNDARIES and ORDERED. A unit that
 * fills the hand-over is taken by Link before the binding looks at the next frame (the
 * step of the conn: events, pump, events); a Link that does not take it is waited for two
 * passes, then the next first frame is answered with OVFLW (CAN_RX_FULL). A write that
 * the port refuses is offered again for WOULD_BLOCK (N_As and N_Ar run from the first
 * offer), ends the transfer for IO and for UNSUPPORTED (counted CAN_N_AS or CAN_N_AR).
 * Not run on a real controller: only on the simulated bus and over the test-only UDP
 * frame port (link/platforms/stacks/can/udp). The caller gives the state
 * (tpp_link_can_state), a buffer of TPP_LINK_CAN_BUFFER_H(unit, H) bytes and the two
 * identifiers.
 * @ingroup link_can */
#ifndef TPP_LINK_DRIVERS_CAN_CAN_H_
#define TPP_LINK_DRIVERS_CAN_CAN_H_

#include <stdint.h>

#include "link/drivers/can/isotp_tx.h"
#include "link/drivers/conn/conn.h"
#include "link/platforms/stacks/can/can.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The default unit size of the binding (spec.md 4.8): the packet and its trailer. */
#define TPP_LINK_CAN_DEFAULT_UNIT 244u
/** The most complete units that may wait for Link (H of spec.md 4.8). */
#define TPP_LINK_CAN_MAX_HAND_OVER 64u
/** The bytes of buffer a link needs for a unit size and a hand-over of h units: the unit
 * being sent, h slots for the units being received or complete, and the length of each
 * slot. */
#define TPP_LINK_CAN_BUFFER_H(unit, h) ((1u + (h)) * (unit) + 4u * (h))
/** The bytes of buffer a link needs for a unit size and the default hand-over of 1. */
#define TPP_LINK_CAN_BUFFER(unit) TPP_LINK_CAN_BUFFER_H(unit, 1u)

/** The state of one CAN link: caller storage, zeroed before the factory; the fields are
 * the driver's. */
typedef struct tpp_link_can_state {
    tpp_isotp_tx tx;        /**< the sender */
    tpp_isotp_rx rx;        /**< the receiver */
    tpp_isotp_counters ctr; /**< the counters of the binding */
    /// the port, which the caller owns (Use) or the factory opened (Connect)
    tpp_can *port;
    /** @{ */ uint8_t *txbuf, *rxbuf;
    /**< the unit being sent; the H slots of units being received or complete and not yet
     * taken, then the length of each */                  /** @} */
    /** @{ */ uint64_t fc_at_ms, recover_at_ms; /**< N_Ar runs from here (UINT64_MAX: not running); when to ask the port to leave bus-off */ /** @} */
    /// when to offer a frame that the port refused for room again (UINT64_MAX: none)
    uint64_t retry_at_ms;
    /** @{ */ uint32_t tx_id, rx_id, unit;
    /**< the identifiers of this node's frames and of the peer's; the unit size */ /** @}
                                                                                    */
    /** @{ */ uint32_t hand, head, count, backoff_ms;
    /**< H; the slot of the oldest complete unit; how many complete units wait; the wait
     * before the next recovery */                     /** @} */
    /** @{ */ uint8_t flags, up, up_event, down_event;
    /**< TPP_CAN_F_* of the frames; the transport is up; an UP or a DOWN to report */ /** @} */
    /** @{ */ uint8_t inflight, fc_pending, fc_wait, peer_seen;
    /**< a frame is with the port; an FC to send; the FC is with the port; a frame of the
     * peer came since bus-off */                                 /** @} */
    /** @{ */ uint8_t fc[3], bus_off, passive, has_held; /**< the FC to send; the port is in bus-off; error passive; a data frame is held (below) */ /** @} */
    /// 1: a unit filled the hand-over and Link was not asked yet; 2, 3: passes that
    /// waited for it (two at most); 0: none
    uint8_t fresh;
    /// the data frame that the port refused with WOULD_BLOCK: offered again at every pass
    /// until it is taken or the transfer ends
    tpp_isotp_frame held;
} tpp_link_can_state;

/** The options of a CAN link. Zero is not valid: the port, the state, the buffer and the
 * two identifiers are required. */
typedef struct tpp_link_can_options {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< sizeof and TPP_LINK_ABI_VERSION */ /** @} */
    /// the storage of the port: Connect opens it, Use takes it open
    tpp_can *port;
    /// the state of the link (zeroed)
    tpp_link_can_state *state;
    /// TPP_LINK_CAN_BUFFER_H(unit, hand_over) bytes
    uint8_t *buffer;
    /// their number
    uint32_t buffer_len;
    /** @{ */ uint32_t tx_id, rx_id;
    /**< the identifier of this node's frames and of the peer's: they differ; both 11-bit,
     * or both 29-bit with TPP_CAN_F_EXT in flags */ /** @} */
    /// TPP_CAN_F_EXT, TPP_CAN_F_FD, TPP_CAN_F_BRS (the same at both nodes)
    uint32_t flags;
    /// the frame data length of a first frame: 8 (classic, the default), or 8..64 for FD
    /// (0: 64)
    uint32_t txdl;
    uint32_t unit; /**< the unit size U, 24..65535 (0: 244) */
    /** @{ */ uint32_t bs, stmin;
    /**< what this node announces as a receiver: BS 0..255, STmin 0..127 ms */ /** @}
                                                                                */
    /// H, the complete units that wait for Link: 1..64 (0: 1); more than 1 needs the
    /// buffer of TPP_LINK_CAN_BUFFER_H
    uint32_t hand_over;
} tpp_link_can_options;

/** Opens the port named name (tpp_can_open on options->port) and joins a link to it; the
 * conn owns the port. Errors as tpp_link_conn_begin, plus INVALID_ARGUMENT and
 * UNSUPPORTED. @param conn receives the connection @param name the name of the port
 * @param options the options @param config the configuration @param memory the caller
 * memory for the state @param memory_len the bytes at memory @return TPP_LINK_OK, or an
 * error code as above */
int32_t tpp_link_can_connect(tpp_link_conn *conn, const char *name,
                             const tpp_link_can_options *options,
                             const tpp_link_config *config, void *memory,
                             uint32_t memory_len);

/** Joins a link to a port the caller opened (options->port); closing the conn leaves it
 * open. @param conn receives the connection @param options the options @param config the
 * configuration @param memory the caller memory for the state @param memory_len the bytes
 * at memory @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_can_use(tpp_link_conn *conn, const tpp_link_can_options *options,
                         const tpp_link_config *config, void *memory,
                         uint32_t memory_len);

/**
 * The identifier pair of the fixed 29-bit form (spec.md 4.8 Addressing) for a node with
 address own and a peer with address peer: *tx_id is the identifier of this node's frames
 * with its priority p, *rx_id the peer's with priority q. Use them with TPP_CAN_F_EXT.
 INVALID_ARGUMENT for a priority above 7, an address above 255, or two equal addresses.
 @param own the address of this node @param peer the address of the peer @param p the
 priority of this node's frames, 0 to 7 @param q the priority of the peer's frames, 0 to 7
 @param tx_id receives the identifier this node sends with @param rx_id receives the
 identifier it takes @return the identifier pair of the fixed 29-bit form (spec.md 4.8
 Addressing) for a node with address own and a peer with address peer */
int32_t tpp_link_can_fixed_ids(uint32_t own, uint32_t peer, uint32_t p, uint32_t q,
                               uint32_t *tx_id, uint32_t *rx_id);

/** The counters of the binding of a conn made by this driver; NULL for another conn.
 * @param conn the connection @return the counters, or NULL for a conn of another driver
 */
const tpp_isotp_counters *tpp_link_can_counters(const tpp_link_conn *conn);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_CAN_CAN_H_ */
