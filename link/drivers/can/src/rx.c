// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/src/rx.c
 * The receiver of the ISO-TP engine (spec.md 4.8 Receiver): SF, FF, CF and the frames
 * that do not belong, one reception at a time.
 * @ingroup link_can */
#include <string.h>

#include "link/drivers/can/isotp.h"
#include "tpp/link/codes.h"

/** The states of the receiver. */
enum {
    kIdle = 0 /**< no reception under way */,
    kReceiving = 1 /**< an FF came: consecutive frames are expected */
};

int32_t tpp_isotp_rx_init(tpp_isotp_rx *rx, uint8_t *buf, uint32_t cap,
                          uint32_t max_packet, uint8_t bs, uint8_t stmin,
                          tpp_isotp_counters *ctr) {
    if (rx == NULL || buf == NULL || ctr == NULL ||
        max_packet > TPP_ISOTP_MAX_UNIT - 4u || cap < max_packet + 4u || stmin > 127u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(rx, 0, sizeof *rx);
    rx->buf = buf;
    rx->cap = cap;
    rx->max_packet = max_packet;
    rx->bs = bs;
    rx->stmin = stmin;
    rx->ctr = ctr;
    rx->t_ms = UINT64_MAX;
    return TPP_LINK_OK;
}

void tpp_isotp_rx_abort(tpp_isotp_rx *rx) {
    rx->state = kIdle;
    rx->len = rx->got = 0;
    rx->t_ms = UINT64_MAX;
}

int tpp_isotp_rx_busy(const tpp_isotp_rx *rx) {
    return rx->state == kReceiving;
}

void tpp_isotp_rx_fc_sent(tpp_isotp_rx *rx, uint64_t now_ms) {
    if (rx->state == kReceiving) {
        rx->t_ms = now_ms;
    }
}

int tpp_isotp_rx_tick(tpp_isotp_rx *rx, uint64_t now_ms) {
    if (rx->state != kReceiving || rx->t_ms == UINT64_MAX ||
        now_ms - rx->t_ms < TPP_ISOTP_TIMEOUT_MS) {
        return 0;
    }
    rx->ctr->n_cr++;
    tpp_isotp_rx_abort(rx);
    return 1;
}

/** A unit that is complete: hand it over when there is room, else drop it and count
 * CAN_RX_FULL. @param rx the receiver @param len the unit's bytes @param room non-zero
 * when the hand-over has room @param out receives the unit */
static void deliver(tpp_isotp_rx *rx, uint32_t len, int room, tpp_isotp_rx_out *out) {
    if (!room) {
        rx->ctr->rx_full++;
    } else {
        out->unit = rx->buf;
        out->unit_len = len;
    }
}

/** An FC with the flow status (0 CTS, 2 OVFLW; an OVFLW is 32 00 00) to send. @param out
 * receives the FC @param status the flow status @param bs the block size @param stmin the
 * STmin */
static void answer(tpp_isotp_rx_out *out, uint8_t status, uint8_t bs, uint8_t stmin) {
    out->has_fc = 1;
    tpp_isotp_fc_make(out->fc, bs, stmin);
    out->fc[0] = (uint8_t)(0x30u | status);
}

/** The length of the unit of an SF and where its data begins: the form follows the frame
 * data length (0L, L 1 to 7, up to 8 bytes; 00 and L, L 1 to F - 2, above 8); 0 when the
 * frame is bad. @param d the frame's data @param len its bytes @param at receives where
 * the unit's data begins @return the unit's length, or 0 */
static uint32_t sf_length(const uint8_t *d, uint32_t len, uint32_t *at) {
    uint32_t l;
    if (len <= 8u) {
        l = d[0] & 0x0Fu;
        *at = 1u;
        return l > 7u || 1u + l > len ? 0u : l;
    }
    l = d[0] == 0u ? d[1] : 0u;
    *at = 2u;
    return l > len - 2u ? 0u : l;
}

/** The length of the unit of an FF and where its data begins; 0 when the frame is bad
 * (too short, a length an SF would hold, an escape of 4095 or less). @param d the frame's
 * data @param len its bytes @param at receives where the unit's data begins @return the
 * unit's length, or 0 */
static uint32_t ff_length(const uint8_t *d, uint32_t len, uint32_t *at) {
    uint32_t total;
    if (len < 8u) {
        return 0;
    }
    total = ((uint32_t)(d[0] & 0x0Fu) << 8) | d[1];
    *at = 2u;
    if (total == 0u) {
        if (len < 6u) {
            return 0;
        }
        total = ((uint32_t)d[2] << 24) | ((uint32_t)d[3] << 16) | ((uint32_t)d[4] << 8) |
                d[5];
        if (total <= 4095u) {
            return 0;
        }
        *at = 6u;
    }
    return total <= (len <= 8u ? 7u : len - 2u) ? 0u : total;
}

/** A good FF: a reception starts, or the FF is answered OVFLW (too long for max_packet,
 * or no room). @param rx the receiver @param d the frame's data @param len its bytes
 * @param total the unit's length @param at where the unit's data begins @param room
 * non-zero when the hand-over has room @param out receives the FC */
static void start_reception(tpp_isotp_rx *rx, const uint8_t *d, uint32_t len,
                            uint32_t total, uint32_t at, int room,
                            tpp_isotp_rx_out *out) {
    if (total > rx->max_packet + 4u || !room) {
        rx->ctr->rx_full++;
        answer(out, 2, 0, 0);
        return;
    }
    rx->len = total;
    rx->ff_len = (uint8_t)len;
    rx->got = len - at < total ? len - at : total;
    memcpy(rx->buf, &d[at], rx->got);
    rx->state = kReceiving;
    rx->expect = 1;
    rx->block = rx->bs;
    rx->t_ms = UINT64_MAX;
    answer(out, 0, rx->bs, rx->stmin);
}

/** A consecutive frame: appends its bytes when its sequence number is the one expected,
 * counts and aborts when it is not, and sends flow control at the end of each block.
 * @param rx the receiver @param d the frame's data @param len its bytes @param room
 * non-zero when the hand-over has room @param out receives the unit or the FC */
static void take_cf(tpp_isotp_rx *rx, const uint8_t *d, uint32_t len, int room,
                    tpp_isotp_rx_out *out) {
    if (rx->state != kReceiving) {
        rx->ctr->unexpected++;
        return;
    }
    if ((d[0] & 0x0Fu) != rx->expect) {
        rx->ctr->seq++;
        tpp_isotp_rx_abort(rx);
        return;
    }
    uint32_t n = len - 1u;
    const uint32_t missing = rx->len - rx->got;
    if (len > rx->ff_len ||
        (len < rx->ff_len && n < missing)) { /* longer than the FF, or short and not the
                                                last: its bytes are lost for good */
        rx->ctr->bad_frame++;
        tpp_isotp_rx_abort(rx);
        return;
    }
    if (n > missing) {
        n = missing;
    }
    memcpy(&rx->buf[rx->got], &d[1], n);
    rx->got += n;
    rx->expect = (uint8_t)((rx->expect + 1u) & 15u);
    if (rx->got == rx->len) {
        const uint32_t total = rx->len;
        tpp_isotp_rx_abort(rx);
        deliver(rx, total, room, out);
    } else if (rx->bs != 0u && --rx->block == 0u) {
        rx->block = rx->bs;
        rx->t_ms = UINT64_MAX; /* N_Cr runs again when the port confirms the FC */
        answer(out, 0, rx->bs, rx->stmin);
    }
}

void tpp_isotp_rx_frame(tpp_isotp_rx *rx, uint64_t now_ms, const uint8_t *d, uint32_t len,
                        int room, tpp_isotp_rx_out *out) {
    uint32_t type, l, at = 0;
    memset(out, 0, sizeof *out);
    if (len == 0u || (d[0] >> 4) > 3u) {
        rx->ctr->bad_frame++;
        return;
    }
    type = (uint32_t)d[0] >> 4;
    if (type == 3u) { /* an FC needs 3 bytes (a form fault, counted whatever the engine
                         does); the receiver waits for none */
        rx->ctr->bad_frame += len < 3u;
        rx->ctr->unexpected += len >= 3u;
        return;
    }
    if (type == 2u) {
        take_cf(rx, d, len, room, out);
        if (rx->state == kReceiving && rx->t_ms != UINT64_MAX) {
            rx->t_ms = now_ms;
        }
        return;
    }
    l = type == 0u ? sf_length(d, len, &at) : ff_length(d, len, &at);
    if (l == 0u) {
        rx->ctr->bad_frame++;
        return;
    }
    if (rx->state == kReceiving) {
        rx->ctr->unexpected++;
        tpp_isotp_rx_abort(rx);
    }
    if (type == 1u) {
        start_reception(rx, d, len, l, at, room, out);
        return;
    }
    if (!room) { /* the buffer may hold a unit that is not taken yet: touch nothing */
        rx->ctr->rx_full++;
        return;
    }
    memcpy(rx->buf, &d[at], l);
    deliver(rx, l, room, out);
}
