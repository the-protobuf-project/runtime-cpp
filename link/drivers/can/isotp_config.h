// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/isotp_config.h
 * The range checks of the settings of the CAN binding (spec.md 4.8, "What a deployment
 * configures"), implemented in src/config.c: OK, or INVALID_ARGUMENT for a setting out of
 * its range. Included by isotp.h.
 * @ingroup link_can */
#ifndef TPP_LINK_DRIVERS_CAN_ISOTP_CONFIG_H_
#define TPP_LINK_DRIVERS_CAN_ISOTP_CONFIG_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The range checks of 4.8 (What a deployment configures): OK, or INVALID_ARGUMENT for BS
 * above 255 or STmin above 127. @param bs the block size @param stmin the STmin @return
 * the range checks of 4.8 (What a deployment configures) */
int32_t tpp_isotp_check_fc(uint32_t bs, uint32_t stmin);

/** OK, or INVALID_ARGUMENT for a priority above 7 or an address above 255. @param p the
 * priority @param ta the target address @param sa the source address @return TPP_LINK_OK,
 * or an error code as above */
int32_t tpp_isotp_check_fixed(uint32_t p, uint32_t ta, uint32_t sa);

/** OK, or INVALID_ARGUMENT for own equal to peer, or a number that tpp_isotp_check_fixed
 * refuses (p of this node, q of the peer). @param own the address of this node
 * @param peer the address of the peer @param p the priority of this node @param q the
 * priority of the peer @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_check_pair(uint32_t own, uint32_t peer, uint32_t p, uint32_t q);

/** OK, or INVALID_ARGUMENT for a unit size below 24 or above 65535. @param u the unit
 * size @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_check_unit(uint32_t u);

/** OK, or INVALID_ARGUMENT for an explicit pair: bits not 11 or 29, an identifier above
 * its format, or the two equal. @param tx_id the identifier this node sends with
 * @param rx_id the identifier it takes @param bits 11 or 29 @return TPP_LINK_OK, or an
 * error code as above */
int32_t tpp_isotp_check_explicit(uint32_t tx_id, uint32_t rx_id, int bits);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_CAN_ISOTP_CONFIG_H_ */
