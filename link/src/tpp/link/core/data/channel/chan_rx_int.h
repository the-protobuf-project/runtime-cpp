// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_rx_int.h
 * Internal to the channel receive module: what chan_rx.c, chan_rx_slot.c and
 * chan_rx_frag.c share (pending ACK marks, the slot pool, the reassembly timeout).
 * Nothing outside chan_rx*.c includes it.
 * @ingroup link_channel */
#ifndef TPP_LINK_CORE_CHAN_RX_INT_H_
#define TPP_LINK_CORE_CHAN_RX_INT_H_

#include <stdint.h>

#include "tpp/link/core/data/channel/chan_rx.h"
#include "tpp/link/core/layout.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The aux value of a reassembly slot that holds no reserved callee entry. */
#define TPP_LINK_CHRX_NO_ENTRY 0xFFu

/** Marks the final ACK of channel c pending; it supersedes a pending progress ACK
 * (spec.md section 5.3). @param c the channel */
void tpp_link_chrx_mark_final(tpp_link_channel *c);

/** Marks a progress ACK pending for the slot s: its seq and next_offset (a later mark
 * overwrites), and restarts its fragment count. @param l the link @param s the reassembly
 * slot */
void tpp_link_chrx_mark_progress(tpp_link *l, tpp_link_rx_slot *s);

/** The slot pool: the free slot for a message of channel (slot 0 for channel 0, else the
 * first free of 1..rx_slots); NOT_FOUND when none. @param l the link @param channel the
 * channel of the message @return the index of the slot, or NOT_FOUND */
int32_t tpp_link_chrx_alloc(const tpp_link *l, uint32_t channel);

/** Restarts the reassembly timer of slot s from now. @param l the link @param s the
 * reassembly slot */
void tpp_link_chrx_touch(const tpp_link *l, tpp_link_rx_slot *s);

/** Frees the Reserved callee entry that the REQUEST of header h holds (a message that got
 * no slot), if there is one. @param l the link @param h the header of the REQUEST */
void tpp_link_chrx_unreserve(tpp_link *l, const tpp_link_msg_head *h);

/** The index of the Reserved callee entry of call_id, or TPP_LINK_CHRX_NO_ENTRY. @param l
 * the link @param call_id the id of the call @return the index of the entry, or
 * TPP_LINK_CHRX_NO_ENTRY */
uint32_t tpp_link_chrx_entry(const tpp_link *l, uint32_t call_id);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_CHAN_RX_INT_H_ */
