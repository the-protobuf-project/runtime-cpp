// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/receive/rx_sealed.c
 * A SEALED packet at a required side (spec.md sections 3.5 and 3.7), after the CRC and
 * the size check of receive.c: the checks 1 to 8 in their order. The inner packet that
 * comes out goes on in tpp_link_rx_unit as if it had arrived plain from step 5 on (check
 * 9 is that step), without the PLAIN rule. The checks 3 to 7 are in the security library
 * (sec_rx.c). The parse of the inner packet is not here: one packet structure on the
 * stack serves both kinds of packet.
 * @ingroup link_receive */
#include "tpp/link/core/io/receive/receive.h"

#include "tpp/link/core/events/events.h"
#include "tpp/link/core/session/hello.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/security/sec.h"

#if TPP_LINK_SECURITY

int tpp_link_rx_sealed(tpp_link *l, const uint8_t *unit, uint32_t n,
                       const uint8_t **inner, uint32_t *inner_len) {
    uint32_t type;
    if ((unit[0] & 0x0Fu) != 0u) { /* check 1 (step 5): a flag bit */
        tpp_link_cnt_inc(l, TPP_LINK_C_RESERVED_FLAG);
        return 0;
    }
    if (l->session.state == TPP_LINK_STATE_CLOSED ||
        l->session.state == TPP_LINK_STATE_HELLO) { /* check 2 */
        tpp_link_cnt_inc(l, TPP_LINK_C_NOT_ESTABLISHED);
        if (l->session.state == TPP_LINK_STATE_HELLO) {
            (void)tpp_link_hello_stray(l); /* a HELLO is sent; in CLOSED nothing is */
        }
        return 0;
    }
    if (tpp_link_sec_open(l, unit, n, inner, inner_len) !=
        TPP_LINK_OK) { /* checks 3 to 7, counted there */
        return 0;
    }
    type = (uint32_t)(((*inner)[0] >> 4) & 3u);
    if (((*inner)[0] & 0xC0u) != 0u ||
        (type != (uint32_t)TPP_LINK_PT_DATA &&
         type != (uint32_t)TPP_LINK_PT_ACK)) { /* check 8: not format 0, or a HELLO or a
                                                  SEALED packet inside */
        tpp_link_cnt_inc(l, TPP_LINK_C_BAD_TYPE);
        return 0;
    }
    return 1;
}

#endif /* TPP_LINK_SECURITY */
