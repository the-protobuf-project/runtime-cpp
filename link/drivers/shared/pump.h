// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/shared/pump.h
 * The application loop of api.md sections 2 and 7 as one step: Link never calls a transport, so this moves the bytes
 * between a link and a transport's operations. One step: receive everything the transport has (each unit to
 * tpp_link_receive), tick, then send units from tpp_link_poll_send until it gives none. A unit the transport
 * refuses with WOULD_BLOCK is kept in the tx buffer and sent first on the next step, and poll_send is not asked for
 * another before it went out (a taken unit is never dropped on a refusal). A hard send error drops the unit and is
 * counted. now_ms is the caller's clock, real or virtual. No allocation, no globals; the buffers are the caller's.
 * @ingroup link_shared */
#ifndef TPP_HOST_PUMP_PUMP_H_
#define TPP_HOST_PUMP_PUMP_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Units or chunks moved per direction in one step when the configuration gives no budget. */
#define TPP_HOST_PUMP_DEFAULT_BUDGET 256u

/** What the caller gives: the link, the transport, and two buffers (tx at least tpp_link_wire_unit_size bytes). */
typedef struct tpp_host_pump_config {
    tpp_link *link;                    /**< the link it moves units for */
    const tpp_link_transport_ops *ops; /**< copied */
    uint8_t *tx_buf;                   /**< poll_send writes here; a refused unit waits here */
    uint32_t tx_cap;                   /**< bytes at tx_buf */
    uint8_t *rx_buf;                   /**< the transport receives here: at least the mtu (a datagram) or any size (a stream) */
    uint32_t rx_cap;                   /**< bytes at rx_buf */
    uint32_t budget;                   /**< at most this many receives and this many sends per step; 0 = the default */
} tpp_host_pump_config;

/** What the pump did, counted from init. */
typedef struct tpp_host_pump_stats {
    /** @{ */ uint64_t rx_units, rx_bytes; /**< units (or chunks) and bytes handed to tpp_link_receive */ /** @} */
    /** @{ */ uint64_t tx_units, tx_bytes; /**< units and bytes the transport accepted */                 /** @} */
    uint64_t tx_blocked; /**< sends refused with WOULD_BLOCK (the unit was kept) */
    uint64_t tx_failed;  /**< units dropped after a hard send error */
} tpp_host_pump_stats;

/** The pump state; it lives in caller memory. held_len is the length of the kept unit in tx_buf, 0 when none. */
typedef struct tpp_host_pump {
    tpp_host_pump_config cfg;   /**< the configuration, as given to init */
    tpp_link_transport_ops ops; /**< the transport, copied from cfg.ops */
    uint32_t held_len;          /**< the length of the unit kept in tx_buf after WOULD_BLOCK, 0 when none */
    tpp_host_pump_stats stats;  /**< what the pump did */
} tpp_host_pump;

/** Check and take the configuration; INVALID_ARGUMENT for a NULL, a missing operation or an empty buffer. @param p the pump @param cfg the configuration @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_pump_init(tpp_host_pump *p, const tpp_host_pump_config *cfg);

/** One step at now_ms. Returns OK, or the first negative error met (the step still does the rest of its work). @param p the pump @param now_ms the time now, in ms @return TPP_LINK_OK, or the first error met */
int32_t tpp_host_pump_step(tpp_host_pump *p, uint64_t now_ms);

/** Length of the unit kept after a refusal (0: none); while it is non-zero the transport is full. @param p the pump @return the length of the kept unit, 0 when none */
uint32_t tpp_host_pump_held(const tpp_host_pump *p);

/** Copy the counters to out. @param p the pump @param out receives the counters */
void tpp_host_pump_stats_get(const tpp_host_pump *p, tpp_host_pump_stats *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_PUMP_PUMP_H_ */
