// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/src/config.c
 * The range checks of the settings of the CAN binding (spec.md 4.8, "What a deployment
 * configures"): a setting out of its range is refused with INVALID_ARGUMENT, and the
 * driver starts no transport. The same functions are the cases of can.linkvec that end in
 * INVALID_ARGUMENT, so the file and the driver cannot disagree.
 * @ingroup link_can */
#include "link/drivers/can/isotp.h"
#include "tpp/link/codes.h"

int32_t tpp_isotp_check_fc(uint32_t bs, uint32_t stmin) {
    return bs > 255u || stmin > 127u ? TPP_LINK_E_INVALID_ARGUMENT : TPP_LINK_OK;
}

int32_t tpp_isotp_check_fixed(uint32_t p, uint32_t ta, uint32_t sa) {
    return p > 7u || ta > 255u || sa > 255u ? TPP_LINK_E_INVALID_ARGUMENT : TPP_LINK_OK;
}

int32_t tpp_isotp_check_pair(uint32_t own, uint32_t peer, uint32_t p, uint32_t q) {
    if (own == peer) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const int32_t rc = tpp_isotp_check_fixed(p, peer, own);
    return rc != TPP_LINK_OK ? rc : tpp_isotp_check_fixed(q, own, peer);
}

int32_t tpp_isotp_check_unit(uint32_t u) {
    return u < 24u || u > TPP_ISOTP_MAX_UNIT ? TPP_LINK_E_INVALID_ARGUMENT : TPP_LINK_OK;
}

int32_t tpp_isotp_check_explicit(uint32_t tx_id, uint32_t rx_id, int bits) {
    const uint32_t top = bits == 29 ? 0x1FFFFFFFu : 0x7FFu;
    if ((bits != 11 && bits != 29) || tx_id == rx_id || tx_id > top || rx_id > top) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return TPP_LINK_OK;
}
