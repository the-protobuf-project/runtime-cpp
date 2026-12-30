// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/receive/rx_data.c
 * The DATA entry point of the receive pipeline (spec.md sections 5.1 to 5.4 and 6.2): the
 * absent channel, the ACKREQ rules, the sequence verdict, the reassembly and the delivery
 * of a complete message with its final ACK. The admission checks are in rx_admit.c.
 * @ingroup link_receive */
#include "tpp/link/core/data/channel/chan_rx.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/message/messages.h"
#include "tpp/link/core/io/receive/receive.h"
#include "tpp/link/core/io/receive/rx_data.h"
#include "tpp/link/core/session/setup.h"
#include "tpp/link/security/sec.h"

enum {
    NO_KIND = 0xFF /**< a kind no opcode has: see refuse */
};

/** The message of kind (the packet's, or the slot's for a continuation: its own nibble is
 * not looked at) is refused with status: counted; an acknowledged one gets the final ACK
 * and consumes its seq, and loses its slot. kind NO_KIND is a continuation that found no
 * slot. @param l the link @param p the parsed packet @param status the final ACK status
 * @param kind the kind of the message, or NO_KIND */
static void refuse(tpp_link *l, const tpp_link_pkt *p, uint32_t status, uint32_t kind) {
    int32_t idx;
    tpp_link_cnt_refused(l, status);
    if ((p->flags & TPP_LINK_PF_ACKREQ) != 0u) {
        idx = tpp_link_chrx_find(l, p->channel, 1u, p->seq);
        if (idx >= 0) {
            (void)tpp_link_chrx_free(l, (uint32_t)idx);
        }
#if TPP_LINK_SECURITY
        if (p->channel == 0u && tpp_link_sec_required(l)) {
            tpp_link_sec_finished(l, kind); /* the note of spec.md section 3.7 */
        }
#endif
        (void)tpp_link_chrx_done(l, p->channel, status);
    }
#if TPP_LINK_SECURITY
    if (p->channel == 0u && kind == (uint32_t)TPP_LINK_OP_SECURE &&
        tpp_link_sec_required(l) &&
        (status == (uint32_t)TPP_LINK_AS_TOO_LARGE ||
         status == (uint32_t)TPP_LINK_AS_MALFORMED)) {
        tpp_link_sec_refuse(l, status); /* refused at admission: handled by spec.md
                                           section 8.6, not like a refused SETUP */
    }
#endif
    if (p->channel == 0u && kind == (uint32_t)TPP_LINK_OP_SETUP) {
        (void)tpp_link_setup_refused(
            l, status); /* a refused SETUP stops setup_timeout (spec.md section 8.6) */
    }
}

/** A complete message: the application's own answer is the final ACK status (spec.md
 * section 7.3). @param l the link @param p the parsed packet @param m the complete
 * message */
static void deliver(tpp_link *l, const tpp_link_pkt *p, const tpp_link_rx_msg *m) {
    uint32_t status = (uint32_t)TPP_LINK_AS_OK;
    int32_t rc, idx;
    if (p->channel == 0u) {
        rc = tpp_link_ctl_deliver(l, m->head.kind, m->payload, m->payload_len, &status);
    } else {
        rc = tpp_link_msg_deliver(l, m, &status);
    }
    if (rc != TPP_LINK_OK) {
        status = (uint32_t)TPP_LINK_AS_UNSUPPORTED;
    }
    idx = tpp_link_chrx_find(l, p->channel,
                             (p->flags & TPP_LINK_PF_ACKREQ) != 0u ? 1u : 0u, p->seq);
    if (idx >= 0) { /* the slot that held the message (the payload was read above) */
        (void)tpp_link_chrx_free(l, (uint32_t)idx);
    }
    if (status != (uint32_t)TPP_LINK_AS_OK) {
        refuse(l, p, status, m->head.kind);
    } else if ((p->flags & TPP_LINK_PF_ACKREQ) != 0u) {
#if TPP_LINK_SECURITY
        if (p->channel == 0u && tpp_link_sec_required(l)) {
            tpp_link_sec_finished(l, m->head.kind);
        }
#endif
        (void)tpp_link_chrx_done(l, p->channel, status);
    }
}

/** Runs the outcome of a fragment: BUSY refuses, COMPLETE delivers. @param l the link
 * @param p the parsed packet @param outcome the outcome of the fragment @param m the
 * message when complete */
static void outcome_of(tpp_link *l, const tpp_link_pkt *p, uint32_t outcome,
                       const tpp_link_rx_msg *m) {
    if (outcome == (uint32_t)TPP_LINK_FR_BUSY) {
        refuse(l, p, (uint32_t)TPP_LINK_AS_BUSY,
               p->offset > 0u ? (uint32_t)NO_KIND : (uint32_t)p->kind);
    } else if (outcome == (uint32_t)TPP_LINK_FR_COMPLETE) {
        deliver(l, p, m);
    }
}

/** A whole message (or a first fragment that holds it all) after admission. @param l the
 * link @param p the parsed packet @param h the message header */
static void whole(tpp_link *l, const tpp_link_pkt *p, const tpp_link_msg_head *h) {
    tpp_link_rx_msg m;
    memset(&m, 0, sizeof m);
    m.payload = &p->body[h->size];
    m.payload_len = p->body_len - h->size;
    m.head = *h;
    m.channel = p->channel;
    m.ackreq = (uint8_t)((p->flags & TPP_LINK_PF_ACKREQ) != 0u ? 1u : 0u);
    m.seq = p->seq;
    deliver(l, p, &m);
}

/** A whole message or a first fragment whose sequence verdict is NEW. @param l the link
 * @param p the parsed packet */
static void first(tpp_link *l, const tpp_link_pkt *p) {
    tpp_link_msg_head h;
    tpp_link_rx_msg m;
    uint32_t status = (uint32_t)TPP_LINK_AS_OK;
    uint32_t outcome = (uint32_t)TPP_LINK_FR_DROPPED;
    int ackreq = (p->flags & TPP_LINK_PF_ACKREQ) != 0u;
    int frag = (p->flags & TPP_LINK_PF_FRAG) != 0u;
    int r = tpp_link_rx_precheck(l, p, &h, &status);
    if (r == TPP_LINK_ADM_DROP) {
        return;
    }
    if (!ackreq) { /* a best-effort message is accepted: its seq is the newest, an older
                      slot of the channel is dropped */
        (void)tpp_link_chrx_accept(l, p);
    }
    if (r == TPP_LINK_ADM_REFUSE) {
        refuse(l, p, status, p->kind);
        return;
    }
    memset(&m, 0, sizeof m);
    if (frag && p->body_len - h.size < p->total_len) { /* a fragmented message */
        if (ackreq && tpp_link_chrx_find(l, p->channel, 1u, p->seq) >=
                          0) { /* a repeat of its first fragment: no new admission */
            (void)tpp_link_chrx_fragment(l, p, NULL, &outcome, &m);
            return;
        }
        r = tpp_link_rx_admit(l, p, &h, &status);
        if (r == TPP_LINK_ADM_PASS) {
            (void)tpp_link_chrx_fragment(l, p, &h, &outcome, &m);
            outcome_of(l, p, outcome, &m);
        }
    } else {
        r = tpp_link_rx_admit(l, p, &h, &status);
        if (r == TPP_LINK_ADM_PASS) {
            whole(l, p, &h);
        }
    }
    if (r == TPP_LINK_ADM_REFUSE) {
        refuse(l, p, status, p->kind);
    }
}

int32_t tpp_link_rx_data(tpp_link *l, const tpp_link_pkt *p) {
    uint32_t verdict = (uint32_t)TPP_LINK_SEQ_NEW;
    if (p->channel >= l->kept.channels) { /* spec.md section 5.1: only NO_CHANNEL is
                                             counted; ACKREQ gets the one global answer */
        tpp_link_cnt_inc(l, TPP_LINK_C_NO_CHANNEL);
        if ((p->flags & TPP_LINK_PF_ACKREQ) != 0u) {
            (void)tpp_link_chrx_absent(l, p->channel, p->seq);
        }
        return TPP_LINK_OK;
    }
    if (tpp_link_rx_protocol(l, p)) {
        tpp_link_cnt_inc(l, TPP_LINK_C_PROTOCOL);
        return TPP_LINK_OK;
    }
    (void)tpp_link_chrx_seq(l, p, &verdict);
    if (verdict != (uint32_t)TPP_LINK_SEQ_NEW) {
        return TPP_LINK_OK;
    }
    if ((p->flags & TPP_LINK_PF_FRAG) != 0u &&
        p->offset > 0u) { /* a continuation: the slot decides */
        tpp_link_rx_msg m;
        uint32_t outcome = (uint32_t)TPP_LINK_FR_DROPPED;
        memset(&m, 0, sizeof m);
        (void)tpp_link_chrx_fragment(l, p, NULL, &outcome, &m);
        outcome_of(l, p, outcome, &m);
    } else {
        first(l, p);
    }
    return TPP_LINK_OK;
}
