/**
 * @file rx_sealed.c
 * A SEALED packet at a required side (spec.md sections 3.5 and 3.7), after the CRC and the size check of receive.c: the nine checks in their order, then the inner packet,
 * which goes on as if it had arrived plain from step 5 on, without the PLAIN rule. The checks 3 to 7 are in the security library (sec_rx.c).
 */
#include "tpp/link/core/receive.h"

#include "tpp/link/core/events.h"
#include "tpp/link/core/hello.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/security/sec.h"

#if TPP_LINK_SECURITY

void tpp_link_rx_sealed(tpp_link *l, const uint8_t *unit, uint32_t n) {
    tpp_link_pkt p;
    const uint8_t *in = NULL;
    uint32_t in_len = 0u;
    uint32_t type;
    if ((unit[0] & 0x0Fu) != 0u) { /* check 1 (step 5): a flag bit */
        tpp_link_cnt_inc(l, TPP_LINK_C_RESERVED_FLAG);
        return;
    }
    if (l->session.state == TPP_LINK_STATE_CLOSED || l->session.state == TPP_LINK_STATE_HELLO) { /* check 2 */
        tpp_link_cnt_inc(l, TPP_LINK_C_NOT_ESTABLISHED);
        if (l->session.state == TPP_LINK_STATE_HELLO) {
            (void)tpp_link_hello_stray(l); /* a HELLO is sent; in CLOSED nothing is */
        }
        return;
    }
    if (tpp_link_sec_open(l, unit, n, &in, &in_len) != TPP_LINK_OK) { /* checks 3 to 7, counted there */
        return;
    }
    type = (uint32_t)((in[0] >> 4) & 3u);
    if ((in[0] & 0xC0u) != 0u || (type != (uint32_t)TPP_LINK_PT_DATA && type != (uint32_t)TPP_LINK_PT_ACK)) { /* check 8: not format 0, or a HELLO or a SEALED packet inside */
        tpp_link_cnt_inc(l, TPP_LINK_C_BAD_TYPE);
        return;
    }
    if (tpp_link_pkt_parse(in, in_len, &p) != TPP_LINK_OK) { /* check 9: step 5 on the inner packet; never answered */
        tpp_link_cnt_inc(l, p.drop);
        return;
    }
    tpp_link_sec_rx_plain(l, 0);
    if (p.type == (uint8_t)TPP_LINK_PT_DATA) {
        (void)tpp_link_rx_data(l, &p);
    } else {
        (void)tpp_link_rx_ack(l, &p);
    }
}

#endif /* TPP_LINK_SECURITY */
