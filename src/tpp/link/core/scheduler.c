/**
 * @file scheduler.c
 * The send scheduler (spec.md section 5.5): which packet is returned next in each state, the packet size of a new message and the
 * unit size. Then the unit of one packet for each binding (sections 4.2 to 4.4): the packet alone, plus the CRC trailer, plus the COBS
 * frame with its 00 delimiter and, where section 4.4 asks for it, the extra 00 in front. The packet sits in the unit buffer itself, so no
 * second buffer is needed: on a stream binding it is staged at the tail of the buffer and encoded forward into the head.
 */
#include "tpp/link/core/scheduler.h"

#include "tpp/link/core/api.h"
#include "tpp/link/core/chan_rx.h"
#include "tpp/link/core/chan_tx.h"
#include "tpp/link/core/events.h"
#include "tpp/link/core/hello.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/packet.h"
#include "tpp/link/frame/cobs.h"
#include "tpp/link/frame/crc32.h"

/* The most content bytes (packet and trailer) whose frame, 00 delimiter and extra 00 fit cap: n + ceil(n / 254) + 2 <= cap. */
static uint32_t content_cap(uint32_t cap) {
    uint32_t m = cap < 2u ? 0u : cap - 2u;
    return m - (m / 255u + (m % 255u != 0u ? 1u : 0u)); /* ceil(m / 255) without the overflow of m + 254 */
}

uint8_t *tpp_link_sched_stage(const tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *room) {
    uint32_t n = tpp_link_cfg_stream(&l->kept) != 0 ? content_cap(cap) : cap;
    uint32_t trailer = tpp_link_cfg_crc(&l->kept) != 0 ? (uint32_t)TPP_LINK_CRC_BYTES : 0u;
    *room = 0u;
    if (out == NULL || n <= trailer) {
        return NULL;
    }
    *room = n - trailer;
    return tpp_link_cfg_stream(&l->kept) != 0 ? out + (cap - n) : out;
}

/* Appends the CRC trailer of packet (at p, len bytes): the prefix is zero for a HELLO, else my nonce then the peer nonce. */
static void put_trailer(const tpp_link *l, uint8_t *p, uint32_t len) {
    uint32_t crc = 0u;
    int hello = ((p[0] >> 4) & 3u) == (uint8_t)TPP_LINK_PT_HELLO;
    (void)tpp_link_crc32_packet(hello ? 0u : l->session.my_nonce, hello ? 0u : l->session.peer_nonce, p, len, &crc);
    p[len] = (uint8_t)(crc & 0xFFu);
    p[len + 1u] = (uint8_t)((crc >> 8) & 0xFFu);
    p[len + 2u] = (uint8_t)((crc >> 16) & 0xFFu);
    p[len + 3u] = (uint8_t)(crc >> 24);
}

/* Canonical COBS (section 4.4) from in to out, forward byte by byte, so that out may start below in as long as it never catches up
 * with it; the unit buffer's slack (one code byte per 254 and two more) keeps it behind. tpp_link_cobs_encode needs separate buffers. */
static uint32_t cobs_forward(const uint8_t *in, uint32_t len, uint8_t *out) {
    uint32_t i = 0u;
    uint32_t o = 0u;
    for (;;) {
        uint32_t code_at = o++;
        uint32_t run = 0u;
        while (run < 254u && run < len - i && in[i + run] != 0u) {
            out[o++] = in[i + run];
            run++;
        }
        out[code_at] = (uint8_t)(run + 1u);
        i += run;
        if (run == 254u) {
            if (i == len) {
                break; /* no extra block after a full run at the end */
            }
        } else if (i < len) {
            i++; /* the zero that ended the run, even when it was the last byte (a final block 01 follows) */
        } else {
            break;
        }
    }
    return o;
}

/* Stream binding: [00] COBS(packet [trailer]) 00, the extra 00 on the first frame after up and 100 ms or more after the last frame taken. */
static int32_t frame_stream(tpp_link *l, uint8_t *stage, uint32_t len, uint8_t *out, uint32_t *out_len) {
    tpp_link_session *s = &l->session;
    uint32_t lead = ((s->flags2 & TPP_LINK_SF2_LEAD_ZERO) != 0u ||
                     tpp_link_time_since(tpp_link_now(l), s->frame_taken, (uint32_t)TPP_LINK_HELLO_GAP_MS)) ? 1u : 0u;
    uint32_t n = len + (tpp_link_cfg_crc(&l->kept) != 0 ? (uint32_t)TPP_LINK_CRC_BYTES : 0u);
    uint32_t e;
    if (tpp_link_cfg_crc(&l->kept) != 0) {
        put_trailer(l, stage, len);
    }
    if (lead != 0u) {
        out[0] = 0u;
    }
    e = cobs_forward(stage, n, out + lead);
    out[lead + e] = 0u;
    *out_len = lead + e + 1u;
    s->flags2 = (uint8_t)(s->flags2 & (uint8_t)~TPP_LINK_SF2_LEAD_ZERO);
    s->frame_taken = tpp_link_now(l);
    return TPP_LINK_OK;
}

int32_t tpp_link_sched_frame(tpp_link *l, const uint8_t *packet, uint32_t len, uint8_t *out, uint32_t cap, uint32_t *out_len) {
    uint32_t room = 0u;
    uint8_t *stage = tpp_link_sched_stage(l, out, cap, &room);
    if (out_len == NULL || packet == NULL || len == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *out_len = 0u;
    if (stage == NULL || len > room) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    if (packet != stage) {
        memcpy(stage, packet, len); /* a packet built in another buffer */
    }
    if (tpp_link_cfg_stream(&l->kept) != 0) {
        return frame_stream(l, stage, len, out, out_len);
    }
    if (tpp_link_cfg_crc(&l->kept) != 0) {
        put_trailer(l, stage, len);
        len += (uint32_t)TPP_LINK_CRC_BYTES;
    }
    *out_len = len;
    return TPP_LINK_OK;
}

/* The pending ACK of the lowest channel, built into buf; NOT_FOUND when there is none. */
TPP_LINK_NOINLINE static int32_t next_ack(tpp_link *l, uint8_t *buf, uint32_t room, uint32_t *len) {
    tpp_link_pkt ack;
    memset(&ack, 0, sizeof ack);
    if (tpp_link_chrx_next_ack(l, &ack) != TPP_LINK_OK) {
        return TPP_LINK_E_NOT_FOUND;
    }
    return tpp_link_pkt_put_ack(&ack, buf, room, len) == TPP_LINK_OK ? TPP_LINK_OK : TPP_LINK_E_NOT_FOUND;
}

/* The packet of spec.md section 5.5 and its table of what each state may return: CLOSED the queued CLOSE only, HELLO the HELLO,
 * ESTABLISHED and OPEN HELLO, ACKs, then DATA (which in ESTABLISHED is channel 0 only: nothing else is queued before OPEN). */
static int32_t pick(tpp_link *l, uint8_t *buf, uint32_t room, uint32_t *len) {
    uint32_t state = l->session.state;
    if ((l->session.flags & TPP_LINK_SF_CLOSE_PENDING) != 0u) {
        return tpp_link_hello_build_close(l, buf, room, len);
    }
    if (state == TPP_LINK_STATE_CLOSED) {
        return TPP_LINK_E_NOT_FOUND;
    }
    if (tpp_link_hello_pending(l) == TPP_LINK_OK) {
        return tpp_link_hello_build(l, buf, room, len);
    }
    if (state == TPP_LINK_STATE_HELLO) {
        return TPP_LINK_E_NOT_FOUND;
    }
    if (next_ack(l, buf, room, len) == TPP_LINK_OK) {
        return TPP_LINK_OK;
    }
    return tpp_link_chtx_build(l, buf, room, len) == TPP_LINK_OK ? TPP_LINK_OK : TPP_LINK_E_NOT_FOUND;
}

int32_t tpp_link_sched_next(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *out_len) {
    uint32_t room = 0u;
    uint32_t len = 0u;
    uint8_t *stage = tpp_link_sched_stage(l, out, cap, &room);
    int32_t rc;
    *out_len = 0u;
    if (stage == NULL) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    if (pick(l, stage, room, &len) != TPP_LINK_OK) {
        return TPP_LINK_OK; /* nothing to send */
    }
    rc = tpp_link_sched_frame(l, stage, len, out, cap, out_len);
    if (rc != TPP_LINK_OK) {
        *out_len = 0u;
        return rc;
    }
    tpp_link_cnt_inc(l, TPP_LINK_C_PACKETS_OUT);
    return TPP_LINK_OK;
}

int32_t tpp_link_sched_packet_size(const tpp_link *l, uint32_t *size) {
    return tpp_link_chtx_packet_size(l, size); /* the data layer needs it too, and sits below this one */
}

int32_t tpp_link_sched_set_mtu(tpp_link *l, uint32_t mtu) {
    uint32_t usable = 0u;
    uint32_t i;
    l->session.mtu = (uint16_t)mtu; /* the caller checked 20..65535 (24 with the CRC trailer on a datagram binding) */
    (void)tpp_link_chtx_packet_size(l, &usable);
    for (i = 0u; i <= (uint32_t)l->kept.tx_slots; i++) { /* a message in flight keeps its packet size: a smaller unit cannot carry it any more */
        const tpp_link_tx_slot *s = tpp_link_txs_c(l, i);
        if ((s->state == (uint8_t)TPP_LINK_TS_SENDING || s->state == (uint8_t)TPP_LINK_TS_WAIT_ACK) && (uint32_t)s->packet_size > usable) {
            (void)tpp_link_ev_request_loss(l, (uint32_t)TPP_LINK_LOST_MTU); /* tpp_link_set_mtu settles it before it returns */
            break;
        }
    }
    return TPP_LINK_OK;
}
