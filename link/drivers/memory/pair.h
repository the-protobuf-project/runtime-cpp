// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/memory/pair.h
 * An in-memory pair of transport endpoints (api.md section 7) for tests: what end 0
 * sends, end 1 receives, and the other way. Queue memory is given by the caller; a full
 * queue answers WOULD_BLOCK. The facts (mtu, flags) are set by the caller, so one pair
 * can stand for BLE, UDP or a serial line:
 *  - with TPP_LINK_T_BOUNDARIES a unit is received whole (or BUFFER_TOO_SMALL and kept);
 * send accepts at most mtu bytes;
 *  - without it the pair is a byte stream: receive returns any chunk, joined across
 * units; send accepts at most unit_max bytes (the framed size), and the queue still
 * counts one slot per send. The pair claims exactly the flags it is given and loses
 * nothing; combine it with badlink to make it lose.
 * @ingroup link_memory */
#ifndef TPP_HOST_PAIR_PAIR_H_
#define TPP_HOST_PAIR_PAIR_H_

#include <stdint.h>

#include "link/drivers/memory/queue.h"
#include "tpp/link/transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What the caller gives: the facts, the largest send, and the memory of both queues
 * (TPP_HOST_QUEUE_MEM bytes for n slots). */
typedef struct tpp_host_pair_config {
    /** @{ */ uint32_t mtu, flags;
    /**< the facts, mtu >= 20; flags are TPP_LINK_T_* */ /** @} */
    /// slot size; 0 = mtu; at least mtu; larger only matters for a stream
    uint32_t unit_max;
    uint8_t *mem_ab;     /**< queue end 0 -> end 1 */
    uint32_t mem_ab_len; /**< bytes at mem_ab: TPP_HOST_QUEUE_MEM of the slots */
    uint8_t *mem_ba;     /**< queue end 1 -> end 0 */
    uint32_t mem_ba_len; /**< bytes at mem_ba: TPP_HOST_QUEUE_MEM of the slots */
} tpp_host_pair_config;

/** One end: the queue it sends into, the queue it reads, and the facts it states. */
typedef struct tpp_host_pair_end {
    /** @{ */ tpp_host_queue *tx, *rx;
    /**< the queue this end sends into, and the one it reads */ /** @} */
    /** @{ */ uint32_t mtu, flags;
    /**< the facts this end states: its unit size and its TPP_LINK_T_* flags */ /** @}
                                                                                 */
    /// non-zero after tpp_host_pair_close: send and receive then answer BAD_STATE
    uint32_t closed;
} tpp_host_pair_end;

/** The pair; it lives in caller memory and must outlive the ops taken from it. */
typedef struct tpp_host_pair {
    tpp_host_queue q[2];      /**< the two queues: q[0] from end 0 to end 1, q[1] back */
    tpp_host_pair_end end[2]; /**< the two ends */
} tpp_host_pair;

/** Set up both queues and ends. INVALID_ARGUMENT (bad facts or NULL) or BUFFER_TOO_SMALL
 * (memory holds no unit). @param p the pair @param cfg the configuration @return
 * TPP_LINK_OK, or an error code as above */
int32_t tpp_host_pair_init(tpp_host_pair *p, const tpp_host_pair_config *cfg);

/** Change the facts of both ends later (a larger mtu agreed, say); mtu must stay within
 * the unit_max of init. @param p the pair @param mtu the unit size, within unit_max
 * @param flags the TPP_LINK_T_* facts @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_pair_set_facts(tpp_host_pair *p, uint32_t mtu, uint32_t flags);

/** Fill out with the operations of end 0 or 1 (user = that end, mtu and flags = the facts
 * now). @param p the pair @param end the end, 0 or 1 @param out receives the operations
 * @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_pair_ops(tpp_host_pair *p, uint32_t end, tpp_link_transport_ops *out);

/** Close one end for good: its send and receive (and tpp_host_pair_ops) then answer
 * BAD_STATE; the other end can still send into the queue. Harmless twice. @param p the
 * pair @param end the end, 0 or 1 */
void tpp_host_pair_close(tpp_host_pair *p, uint32_t end);

/** Units waiting to be received at end 0 or 1 (a partly read one counts). @param p the
 * pair @param end the end, 0 or 1 @return units waiting to be received at end 0 or 1 (a
 * partly read one counts) */
uint32_t tpp_host_pair_queued(const tpp_host_pair *p, uint32_t end);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_PAIR_PAIR_H_ */
