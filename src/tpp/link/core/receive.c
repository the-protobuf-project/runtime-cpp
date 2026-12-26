/**
 * @file receive.c
 * The receive pipeline: tpp_link_receive after the argument checks. A datagram unit is handled as it is; a stream chunk goes byte by
 * byte through the frame splitter of spec.md section 4.4 and each frame is COBS-decoded in place. What a receiver does with one unit
 * (section 3.5: the empty unit, the control byte, the CRC trailer with the nonce-pair prefix of section 4.3, the size limit, the
 * parse and the dispatch by type and state) is tpp_link_rx_unit. The DATA entry point is in rx_data.c; the ACK entry point is here.
 */
#include "tpp/link/core/receive.h"

#include "tpp/link/core/api.h"
#include "tpp/link/core/calls_out.h"
#include "tpp/link/core/chan_tx.h"
#include "tpp/link/core/events.h"
#include "tpp/link/core/hello.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/report.h"
#include "tpp/link/frame/cobs.h"
#include "tpp/link/frame/crc32.h"

/* A complete frame of the frame buffer: decode it in place and hand the unit on. COBS error: drop; nothing left: an empty frame. */
static void take_frame(tpp_link *l, uint8_t *buf) {
    uint32_t n = 0u;
    uint32_t len = l->decoder.frame_len;
    if (tpp_link_cobs_decode(buf, len, buf, len, &n) != TPP_LINK_OK) {
        tpp_link_cnt_inc(l, TPP_LINK_C_COBS);
    } else {
        (void)tpp_link_rx_unit(l, buf, n); /* n = 0 is the empty unit of section 3.5 step 1 */
    }
}

/* One chunk of a stream: the splitter keeps its state between calls. */
static void feed_stream(tpp_link *l, const uint8_t *data, uint32_t len) {
    uint8_t *buf = tpp_link_frame_buf(l);
    uint32_t fmax = tpp_link_cfg_frame_cap(&l->kept);
    uint32_t i;
    for (i = 0u; i < len; i++) {
        uint32_t result = (uint32_t)TPP_LINK_STREAM_MORE;
        if (tpp_link_cobs_stream_push(&l->decoder, buf, fmax, data[i], &result) != TPP_LINK_OK) {
            return;
        }
        if (result == (uint32_t)TPP_LINK_STREAM_EMPTY) {
            tpp_link_cnt_inc(l, TPP_LINK_C_EMPTY_FRAME);
        } else if (result == (uint32_t)TPP_LINK_STREAM_TOO_LONG) {
            tpp_link_cnt_inc(l, TPP_LINK_C_FRAME_TOO_LONG);
        } else if (result == (uint32_t)TPP_LINK_STREAM_FRAME) {
            take_frame(l, buf);
            (void)tpp_link_rx_settle(l); /* a loss asked for by this unit comes before the next frame */
        }
    }
}

int32_t tpp_link_rx_input(tpp_link *l, const uint8_t *data, uint32_t len) {
    if (tpp_link_cfg_stream(&l->kept) != 0) {
        feed_stream(l, data, len);
    } else {
        (void)tpp_link_rx_unit(l, data, len);
    }
    (void)tpp_link_rx_settle(l);
    return TPP_LINK_OK;
}

int32_t tpp_link_rx_settle(tpp_link *l) {
    uint32_t cause = 0u;
    if (tpp_link_ev_take_loss(l, &cause) == TPP_LINK_OK &&
        (l->session.state == TPP_LINK_STATE_ESTABLISHED || l->session.state == TPP_LINK_STATE_OPEN)) {
        (void)tpp_link_session_lose(l, cause);
    }
    return TPP_LINK_OK;
}

/* Reads the u32 little-endian trailer at p. */
static uint32_t trailer_at(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Step 3: strips the trailer and compares it; *n is the packet length. False (CRC counted) for a bad unit. HELLO has the zero prefix; a
 * DATA or ACK packet is not compared in CLOSED and HELLO (no nonce pair is agreed), else the prefix is peer nonce then my nonce. */
static int check_crc(tpp_link *l, const uint8_t *unit, uint32_t len, uint32_t type, uint32_t *n) {
    const tpp_link_session *s = &l->session;
    uint32_t crc = 0u;
    int agreed = s->state == TPP_LINK_STATE_ESTABLISHED || s->state == TPP_LINK_STATE_OPEN;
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

/* Steps 6 and 7 for a parsed packet. */
static void dispatch(tpp_link *l, const tpp_link_pkt *p) {
    uint32_t state = l->session.state;
    if (state == TPP_LINK_STATE_CLOSED) { /* everything is dropped; nothing is ever sent */
        tpp_link_cnt_inc(l, TPP_LINK_C_NOT_ESTABLISHED);
    } else if (p->type == (uint8_t)TPP_LINK_PT_HELLO) {
        (void)tpp_link_hello_packet(l, p);
    } else if (state == TPP_LINK_STATE_HELLO) {
        tpp_link_cnt_inc(l, TPP_LINK_C_NOT_ESTABLISHED);
        (void)tpp_link_hello_stray(l);
    } else if (p->type == (uint8_t)TPP_LINK_PT_DATA) {
        (void)tpp_link_rx_data(l, p);
    } else {
        (void)tpp_link_rx_ack(l, p);
    }
}

int32_t tpp_link_rx_unit(tpp_link *l, const uint8_t *unit, uint32_t len) {
    tpp_link_pkt p;
    uint32_t n = len;
    uint32_t type;
    if (len == 0u || unit == NULL) { /* step 1 */
        tpp_link_cnt_inc(l, TPP_LINK_C_EMPTY_FRAME);
        return TPP_LINK_OK;
    }
    tpp_link_cnt_inc(l, TPP_LINK_C_PACKETS_IN);
    type = (uint32_t)((unit[0] >> 4) & 3u);
    if ((unit[0] & 0xC0u) != 0u) { /* step 2: the format first, then the type, before the CRC */
        tpp_link_cnt_inc(l, TPP_LINK_C_BAD_FORMAT);
        return TPP_LINK_OK;
    }
    if (type == 3u) {
        tpp_link_cnt_inc(l, TPP_LINK_C_BAD_TYPE);
        return TPP_LINK_OK;
    }
    if (tpp_link_cfg_crc(&l->kept) != 0 && !check_crc(l, unit, len, type, &n)) {
        return TPP_LINK_OK;
    }
    if (n > (uint32_t)l->kept.max_packet) { /* step 4: every type, every binding, after framing and CRC removal */
        tpp_link_cnt_inc(l, TPP_LINK_C_OVERSIZE);
        return TPP_LINK_OK;
    }
    if (tpp_link_pkt_parse(unit, n, &p) != TPP_LINK_OK) { /* step 5: never answered, never a stray HELLO */
        tpp_link_cnt_inc(l, p.drop);
        return TPP_LINK_OK;
    }
    dispatch(l, &p);
    return TPP_LINK_OK;
}

int32_t tpp_link_rx_ack(tpp_link *l, const tpp_link_pkt *p) {
    tpp_link_tx_done done;
    if (p->channel >= l->kept.channels) { /* an ACK for a channel this side does not have: dropped, counted, never answered */
        tpp_link_cnt_inc(l, TPP_LINK_C_NO_CHANNEL);
        return TPP_LINK_OK;
    }
    if (tpp_link_chtx_on_ack(l, p, &done) == TPP_LINK_OK) {
        (void)tpp_link_tx_report(l, &done);
    } else if ((p->flags & TPP_LINK_PF_PROGRESS) == 0u && p->status == (uint8_t)TPP_LINK_AS_BUSY) {
        (void)tpp_link_caller_settle(l); /* a BUSY queued the REQUEST of a call that ended for a resend: drop it now (spec.md section 7.4) */
    }
    return TPP_LINK_OK;
}
