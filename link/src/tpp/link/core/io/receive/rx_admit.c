// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/receive/rx_admit.c
 * The admission checks of spec.md section 5.4 for DATA that belong to the channel layer:
 * the ACKREQ column of the table of channel 0 and of the message kinds, the state, the
 * kind or opcode, the message header and its size. The id and the call entry are the
 * message layer's.
 * @ingroup link_receive */
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/message/messages.h"
#include "tpp/link/core/io/receive/rx_data.h"
#include "tpp/link/core/session/setup.h"
#include "tpp/link/core/data/stream/strm.h"
#include "tpp/link/security/sec.h"

int tpp_link_rx_protocol(const tpp_link *l, const tpp_link_pkt *p) {
    int ackreq = (p->flags & TPP_LINK_PF_ACKREQ) != 0u;
    if ((p->flags & TPP_LINK_PF_FRAG) != 0u &&
        p->offset > 0u) { /* a continuation: its kind nibble is not looked at (section 3.2
                             rule 5) */
        return p->channel == 0u && !ackreq; /* only the ban of a best-effort fragment on
                                               channel 0 applies (section 5.4) */
    }
    if (p->channel == 0u) {
        if (p->kind == (uint8_t)TPP_LINK_OP_CLOSE) {
            return ackreq; /* CLOSE is best effort */
        }
        if (p->kind == (uint8_t)TPP_LINK_OP_SETUP ||
            p->kind == (uint8_t)TPP_LINK_OP_PING ||
            (p->kind == (uint8_t)TPP_LINK_OP_SECURE && tpp_link_sec_required(l))) {
            return !ackreq; /* SETUP, PING and (a required side) SECURE need ACKREQ */
        }
        return !ackreq && (p->flags & TPP_LINK_PF_FRAG) !=
                              0u; /* a best-effort fragment is not allowed on channel 0 */
    }
    if (p->kind == (uint8_t)TPP_LINK_KIND_REQUEST ||
        p->kind == (uint8_t)TPP_LINK_KIND_REPLY ||
        p->kind == (uint8_t)TPP_LINK_KIND_CANCEL ||
        (tpp_link_strm_kind(p->kind) &&
         tpp_link_strm_on(l))) { /* the kinds 4 to 8 need ACKREQ at a side that streams (a
                                    side that does not answers them UNSUPPORTED) */
        return !ackreq;
    }
    return 0;
}

/** The payload bytes of the packet after the message header of size head. @param p the
 * parsed packet @param head the header size @return the payload bytes */
static uint32_t payload_in(const tpp_link_pkt *p, uint32_t head) {
    return p->body_len - head;
}

int tpp_link_rx_precheck(tpp_link *l, const tpp_link_pkt *p, tpp_link_msg_head *h,
                         uint32_t *status) {
    int frag = (p->flags & TPP_LINK_PF_FRAG) != 0u;
    int32_t rc;
    memset(h, 0, sizeof *h);
    h->kind = p->kind;
    *status = (uint32_t)TPP_LINK_AS_OK;
    if (p->channel != 0u &&
        (l->session.flags & TPP_LINK_SF_SETUP_RCVD) == 0u) { /* step 3 */
        *status = (uint32_t)TPP_LINK_AS_NOT_OPEN;
        return TPP_LINK_ADM_REFUSE;
    }
    if (p->channel == 0u) { /* step 4 */
        if ((p->kind > (uint8_t)TPP_LINK_OP_CLOSE &&
             !(p->kind == (uint8_t)TPP_LINK_OP_SECURE && tpp_link_sec_required(l))) ||
            (p->kind == (uint8_t)TPP_LINK_OP_SETUP && tpp_link_setup_seen(l))) {
            *status = (uint32_t)TPP_LINK_AS_UNSUPPORTED;
            return TPP_LINK_ADM_REFUSE;
        }
        if (frag && p->body_len == 0u) { /* step 5: channel 0 has no message header, but a
                                            first fragment still needs a payload byte */
            *status = (uint32_t)TPP_LINK_AS_MALFORMED;
            return TPP_LINK_ADM_REFUSE;
        }
    } else { /* steps 4 and 5 */
        rc = (tpp_link_strm_kind(p->kind) && !tpp_link_strm_on(l))
                 ? TPP_LINK_E_UNSUPPORTED
                 : tpp_link_pkt_head(p->kind, p->body, p->body_len, h);
        if (rc == TPP_LINK_E_UNSUPPORTED) {
            *status = (uint32_t)TPP_LINK_AS_UNSUPPORTED;
            return TPP_LINK_ADM_REFUSE;
        }
        if (rc != TPP_LINK_OK ||
            (frag && h->size >= p->body_len)) { /* a first fragment needs a payload byte
                                                   after the header */
            *status = (uint32_t)TPP_LINK_AS_MALFORMED;
            return TPP_LINK_ADM_REFUSE;
        }
    }
    if (frag &&
        payload_in(p, h->size) > p->total_len) { /* step 6: touches no sequence state */
        tpp_link_cnt_inc(l, TPP_LINK_C_BAD_FRAGMENT);
        return TPP_LINK_ADM_DROP;
    }
    return TPP_LINK_ADM_PASS;
}

int tpp_link_rx_admit(tpp_link *l, const tpp_link_pkt *p, tpp_link_msg_head *h,
                      uint32_t *status) {
    uint32_t total =
        (p->flags & TPP_LINK_PF_FRAG) != 0u ? p->total_len : payload_in(p, h->size);
    uint32_t cap =
        p->channel == 0u ? (uint32_t)TPP_LINK_CH0_BYTES : (uint32_t)l->kept.max_message;
    int32_t rc;
    *status = (uint32_t)TPP_LINK_AS_OK;
    if (total > cap) { /* step 7 */
        *status = (uint32_t)TPP_LINK_AS_TOO_LARGE;
        return TPP_LINK_ADM_REFUSE;
    }
    if (p->channel == 0u) {
        return TPP_LINK_ADM_PASS;
    }
    rc = tpp_link_msg_admit(
        l, p, h,
        status); /* step 8: the id and the call entry; the checks above already passed */
    if (rc == TPP_LINK_E_INVALID_ARGUMENT) {
        return TPP_LINK_ADM_DROP;
    }
    if (TPP_LINK_STREAMING &&
        *status ==
            (uint32_t)TPP_LINK_AS_ENDED) { /* step 8 of a stream message of a call that
                                              ended: answered OK, nothing delivered */
        *status = (uint32_t)TPP_LINK_AS_OK;
        return TPP_LINK_ADM_REFUSE; /* with status OK: refuse() consumes the seq and sends
                                       the final ACK OK, and counts nothing */
    }
    if (rc != TPP_LINK_OK) {
        *status = (uint32_t)TPP_LINK_AS_UNSUPPORTED;
    }
    return *status == (uint32_t)TPP_LINK_AS_OK ? TPP_LINK_ADM_PASS : TPP_LINK_ADM_REFUSE;
}
