// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/receive/receive.c
 * The receive pipeline: tpp_link_receive after the argument checks. A datagram unit is
 * handled as it is; a stream chunk goes byte by byte through the frame splitter of
 * spec.md section 4.4 and each frame is COBS-decoded in place (rx_stream.c). What a
 * receiver does with one unit (section 3.5: the empty unit, the control byte, the CRC
 * trailer with the nonce-pair prefix of section 4.3, the size limit, the parse and the
 * dispatch by type and state) is tpp_link_rx_unit. The DATA entry point is in rx_data.c;
 * the ACK entry point is here.
 * @ingroup link_receive */
#include "tpp/link/core/io/receive/receive.h"

#include "tpp/link/core/api.h"
#include "tpp/link/core/data/call/calls_out.h"
#include "tpp/link/core/data/channel/chan_tx.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/session/hello.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/io/receive/report.h"
#include "tpp/link/core/io/trace_pkt.h"
#include "tpp/link/frame/crc32.h"
#include "tpp/link/security/sec.h"

int32_t tpp_link_rx_input(tpp_link *l, const uint8_t *data, uint32_t len) {
    TPP_LINK_TR_UNIT(l, data, 0u); /* no unit yet: a drop of the framing has no size */
    if (tpp_link_cfg_stream(&l->kept) != 0) {
        tpp_link_rx_feed(l, data, len);
    } else {
        (void)tpp_link_rx_unit(l, data, len);
    }
    (void)tpp_link_rx_settle(l);
    return TPP_LINK_OK;
}

int32_t tpp_link_rx_settle(tpp_link *l) {
    uint32_t cause = 0u;
    if (tpp_link_ev_take_loss(l, &cause) == TPP_LINK_OK &&
        (l->session.state == TPP_LINK_STATE_ESTABLISHED ||
         l->session.state == TPP_LINK_STATE_OPEN)) {
        (void)tpp_link_session_lose(l, cause);
    }
    return TPP_LINK_OK;
}

/** Reads the u32 little-endian trailer at p. @param p the four trailer bytes @return the
 * value */
static uint32_t trailer_at(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

/** Step 3: strips the trailer and compares it; *n is the packet length. False (CRC
 * counted) for a bad unit. HELLO has the zero prefix; a DATA or ACK packet is not
 * compared in CLOSED and HELLO (no nonce pair is agreed), else the prefix is peer nonce
 * then my nonce. @param l the link @param unit the unit @param len the bytes at unit
 * @param type the packet type @param n receives the packet length @return 1 when the unit
 * passes, else 0 */
static int check_crc(tpp_link *l, const uint8_t *unit, uint32_t len, uint32_t type,
                     uint32_t *n) {
    const tpp_link_session *s = &l->session;
    uint32_t crc = 0u;
    int agreed =
        s->state == TPP_LINK_STATE_ESTABLISHED || s->state == TPP_LINK_STATE_OPEN;
    if (len < 5u) { /* in every state, before the state is looked at */
        tpp_link_cnt_inc(l, TPP_LINK_C_CRC);
        return 0;
    }
    *n = len - (uint32_t)TPP_LINK_CRC_BYTES;
    if (type != (uint32_t)TPP_LINK_PT_HELLO && !agreed) {
        return 1;
    }
    if (type == (uint32_t)TPP_LINK_PT_HELLO) {
        (void)tpp_link_crc32_packet(0u, 0u, unit, *n, &crc);
    } else {
        (void)tpp_link_crc32_packet(s->peer_nonce, s->my_nonce, unit, *n, &crc);
    }
    if (crc != trailer_at(&unit[*n])) {
        tpp_link_cnt_inc(l, TPP_LINK_C_CRC);
        return 0;
    }
    return 1;
}

#if TPP_LINK_SECURITY
/** The PLAIN rule of spec.md section 3.7: a required side processes only some plain DATA
 * and ACK packets in ESTABLISHED and OPEN. False (PLAIN counted) when it drops this one.
 * A packet that came out of a SEALED packet (sealed) is not plain: the rule does not
 * apply, and the handshake note is told so. @param l the link @param p the parsed packet
 * @param sealed 1 for the inner packet of a SEALED packet @return 1 when it is processed,
 * else 0 */
static int plain_gate(tpp_link *l, const tpp_link_pkt *p, int sealed) {
    if (sealed) {
        tpp_link_sec_rx_plain(l, 0);
        return 1;
    }
    if (!tpp_link_sec_required(l)) {
        return 1; /* an off side processes plain packets as everywhere else in the
                     specification */
    }
    if (!tpp_link_sec_plain_ok(l, p)) {
        tpp_link_cnt_inc(l, TPP_LINK_C_PLAIN);
        return 0;
    }
    tpp_link_sec_rx_plain(l, 1);
    return 1;
}
#endif

/** Steps 6 and 7 for a parsed packet; sealed is 1 for the inner packet of a SEALED packet
 * (a build without security has none). @param l the link @param p the parsed packet
 * @param sealed 1 for the inner packet of a SEALED packet */
static void dispatch(tpp_link *l, const tpp_link_pkt *p, int sealed) {
    uint32_t state = l->session.state;
#if !TPP_LINK_SECURITY
    (void)sealed;
#endif
    if (state ==
        TPP_LINK_STATE_CLOSED) { /* everything is dropped; nothing is ever sent */
        tpp_link_cnt_inc(l, TPP_LINK_C_NOT_ESTABLISHED);
    } else if (p->type == (uint8_t)TPP_LINK_PT_HELLO) {
        (void)tpp_link_hello_packet(l, p);
    } else if (state == TPP_LINK_STATE_HELLO) {
        tpp_link_cnt_inc(l, TPP_LINK_C_NOT_ESTABLISHED);
        (void)tpp_link_hello_stray(l);
    }
#if TPP_LINK_SECURITY
    else if (!plain_gate(l, p, sealed)) {
        return; /* dropped by the PLAIN rule: nothing is sent */
    }
#endif
    else if (p->type == (uint8_t)TPP_LINK_PT_DATA) {
        (void)tpp_link_rx_data(l, p);
    } else {
        (void)tpp_link_rx_ack(l, p);
    }
}

int32_t tpp_link_rx_unit(tpp_link *l, const uint8_t *unit, uint32_t len) {
    tpp_link_pkt p;
    uint32_t n = len;
    uint32_t type;
    int sealed = 0;
    if (len == 0u || unit == NULL) { /* step 1 */
        tpp_link_cnt_inc(l, TPP_LINK_C_EMPTY_FRAME);
        return TPP_LINK_OK;
    }
    tpp_link_cnt_inc(l, TPP_LINK_C_PACKETS_IN);
    TPP_LINK_TR_UNIT(l, unit, len);
    type = (uint32_t)((unit[0] >> 4) & 3u);
    if ((unit[0] & 0xC0u) !=
        0u) { /* step 2: the format first, then the type, before the CRC */
        tpp_link_cnt_inc(l, TPP_LINK_C_BAD_FORMAT);
        return TPP_LINK_OK;
    }
    if (type == 3u &&
        !tpp_link_sec_required(l)) { /* an off side, and a build without security, never
                                        look at a SEALED packet again */
        tpp_link_cnt_inc(l, TPP_LINK_C_BAD_TYPE);
        return TPP_LINK_OK;
    }
    if (tpp_link_cfg_crc(&l->kept) != 0 && !check_crc(l, unit, len, type, &n)) {
        return TPP_LINK_OK;
    }
    if (n > (uint32_t)l->kept.max_packet) { /* step 4: every type, every binding, after
                                               framing and CRC removal */
        tpp_link_cnt_inc(l, TPP_LINK_C_OVERSIZE);
        return TPP_LINK_OK;
    }
#if TPP_LINK_SECURITY
    if (type == 3u) { /* a required side: the packet is checked and opened by section 3.7,
                         and its inner packet goes on from step 5 */
        TPP_LINK_TR_PKT_IN(l, NULL, unit[0], len);
        if (!tpp_link_rx_sealed(l, unit, n, &unit, &n)) {
            return TPP_LINK_OK;
        }
        sealed = 1;
    }
#endif
    if (tpp_link_pkt_parse(unit, n, &p) !=
        TPP_LINK_OK) { /* step 5: never answered, never a stray HELLO */
        tpp_link_cnt_inc(l, p.drop);
        return TPP_LINK_OK;
    }
    if (!sealed) {
        TPP_LINK_TR_PKT_IN(l, &p, unit[0], len);
    }
    dispatch(l, &p, sealed);
    return TPP_LINK_OK;
}

int32_t tpp_link_rx_ack(tpp_link *l, const tpp_link_pkt *p) {
    tpp_link_tx_done done;
    if (p->channel >= l->kept.channels) { /* an ACK for a channel this side does not have:
                                             dropped, counted, never answered */
        tpp_link_cnt_inc(l, TPP_LINK_C_NO_CHANNEL);
        return TPP_LINK_OK;
    }
    if (tpp_link_chtx_on_ack(l, p, &done) == TPP_LINK_OK) {
        (void)tpp_link_tx_report(l, &done);
    } else if ((p->flags & TPP_LINK_PF_PROGRESS) == 0u &&
               p->status == (uint8_t)TPP_LINK_AS_BUSY) {
        (void)tpp_link_caller_settle(
            l); /* a BUSY queued the REQUEST of a call that ended for a resend: drop it
                   now (spec.md section 7.4) */
    }
    return TPP_LINK_OK;
}
