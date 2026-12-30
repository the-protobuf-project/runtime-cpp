// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/isotp_tx.h
 * The sender of the ISO-TP engine (spec.md section 4.8 Sender): one unit on its way at a
 * time, its frames, the FC it takes, its timers N_As and N_Bs. It includes isotp.h: a
 * file that sends includes this header, one that only receives isotp.h.
 * @ingroup link_can */
#ifndef TPP_LINK_DRIVERS_CAN_ISOTP_TX_H_
#define TPP_LINK_DRIVERS_CAN_ISOTP_TX_H_

#include <stdint.h>

#include "link/drivers/can/isotp.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The sender of one direction (caller storage): one unit on its way at a time
 * (spec.md 4.8 Sender). Zero it, then tpp_isotp_tx_init. */
typedef struct tpp_isotp_tx {
    tpp_isotp_split sp;      /**< the split of the unit under way */
    tpp_isotp_counters *ctr; /**< the counters (shared with the receiver) */
    /** @{ */ uint64_t t_ms, cf_at_ms;
    /**< when N_As or N_Bs runs from, or the time the next CF may go; when the last CF was
     * confirmed (UINT64_MAX: none): STmin counts from it, across a block */ /** @} */
    /// the CFs the FC announced and that are not yet sent (0 with bs 0: all)
    uint32_t cfs_left_in_block;
    /** @{ */ uint8_t state, bs, stmin, waits;
    /**< idle, ready, sending, waiting for the port or for an FC; the FC's BS and STmin;
     * the consecutive WAITs */                                   /** @} */
    /** @{ */ uint8_t last, first, fd, txdl; /**< the frame at the port is the last of the unit, is the first; the format and TX_DL of this link */ /** @} */
} tpp_isotp_tx;

/** Prepares a sender for a link of the format fd (0 classic, 1 CAN FD) and TX_DL (8, or
 * an FD length from 8 to 64). INVALID_ARGUMENT for a bad one. @param tx the sender
 * @param fd 1 for CAN FD, 0 for classic @param txdl the TX_DL @param ctr the counters
 * @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_tx_init(tpp_isotp_tx *tx, int fd, uint32_t txdl,
                          tpp_isotp_counters *ctr);

/** Starts the unit (1 to 65535 bytes; it is read until the transfer ends and must not
 * change). BAD_STATE when a unit is on its way; INVALID_ARGUMENT for a bad length.
 * @param tx the sender @param unit the unit, read until the transfer ends @param len its
 * length, 1 to 65535 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_tx_start(tpp_isotp_tx *tx, const uint8_t *unit, uint32_t len);

/** 1 when no unit is on its way. @param tx the sender @return 1 when no unit is on its
 * way, else 0 */
int tpp_isotp_tx_idle(const tpp_isotp_tx *tx);

/** The next frame to hand to the port, when one is due (the first frame; a CF after the
 * FC and after STmin): 1 and *f made, else 0. N_As runs from this call to
 * tpp_isotp_tx_sent. @param tx the sender @param now_ms the time now, in ms @param f
 * receives the frame @return 1 and the frame when one is due, else 0 */
int tpp_isotp_tx_next(tpp_isotp_tx *tx, uint64_t now_ms, tpp_isotp_frame *f);

/** The port confirmed the frame given by tx_next. 1: the unit is all sent (an SF or the
 * last CF: it is complete for the sender), else 0. @param tx the sender @param now_ms the
 * time now, in ms @return 1 when the unit is all sent, else 0 */
int tpp_isotp_tx_sent(tpp_isotp_tx *tx, uint64_t now_ms);

/** Gives the sender a frame that is an FC (3 bytes at least): the next CFs may go (CTS),
 * it waits (WAIT; the fourth in a row aborts), or it aborts. CAN_UNEXPECTED when it waits
 * for none, CAN_BAD_FRAME when short. @param tx the sender @param now_ms the time now, in
 * ms @param data the frame data @param len its length, 3 at least */
void tpp_isotp_tx_fc(tpp_isotp_tx *tx, uint64_t now_ms, const uint8_t *data,
                     uint32_t len);

/** Checks N_As and N_Bs: 1 when one has run out (the transfer is aborted and counted),
 * else 0; the caller then tells the port to abort its queued frames. @param tx the sender
 * @param now_ms the time now, in ms @return 1 when a timer ran out and the transfer was
 * aborted, else 0 */
int tpp_isotp_tx_tick(tpp_isotp_tx *tx, uint64_t now_ms);

/** The time the sender next needs a call (a timer, or STmin), UINT64_MAX when none.
 * @param tx the sender @return the time the sender next needs a call (a timer, or STmin),
 * UINT64_MAX when none */
uint64_t tpp_isotp_tx_due(const tpp_isotp_tx *tx);

/** Ends the transfer under way: the unit is lost; nothing is counted (a transport down,
 * or the end of a failed transfer). @param tx the sender */
void tpp_isotp_tx_abort(tpp_isotp_tx *tx);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_CAN_ISOTP_TX_H_ */
