// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/src/frames.c
 * The functions of the ISO-TP engine that need no state: the frame data lengths, the
 * split of a unit into frames, the flow control frame and the identifiers (spec.md 4.8).
 * @ingroup link_can */
#include <string.h>

#include "link/drivers/can/isotp.h"
#include "tpp/link/codes.h"

/** The valid frame data lengths of CAN FD above 8, in order. */
static const uint8_t kFdLens[] = {12, 16, 20, 24, 32, 48, 64};

uint32_t tpp_isotp_fd_len(uint32_t n) {
    if (n <= 8u) {
        return n;
    }
    for (uint32_t i = 0; i < sizeof kFdLens; i++) {
        if (n <= kFdLens[i]) {
            return kFdLens[i];
        }
    }
    return 0;
}

/** Whether txdl is a valid TX_DL of the format: 8 for classic, a valid frame data length
 * of at least 8 for FD. @param fd non-zero for CAN FD @param txdl the TX_DL @return 1
 * when it is valid, else 0 */
static int txdl_ok(int fd, uint32_t txdl) {
    if (txdl < 8u || txdl > TPP_ISOTP_MAX_FRAME) {
        return 0;
    }
    return fd ? tpp_isotp_fd_len(txdl) == txdl : txdl == 8u;
}

/** The first frame: its PCI into pci (returns how many bytes: 1, 2 or 6) and the unit
 * bytes it holds into *n1. @param fd non-zero for CAN FD @param txdl the TX_DL @param len
 * the unit's bytes @param pci receives the PCI @param n1 receives the unit bytes of the
 * first frame @return the bytes of the PCI */
static uint32_t first_frame(int fd, uint32_t txdl, uint32_t len, uint8_t pci[6],
                            uint32_t *n1) {
    if (len <= 7u) {
        pci[0] = (uint8_t)len;
        *n1 = len;
        return 1u;
    }
    if (fd && txdl > 8u && len <= txdl - 2u) {
        pci[0] = 0;
        pci[1] = (uint8_t)len;
        *n1 = len;
        return 2u;
    }
    if (len <= 4095u) {
        pci[0] = (uint8_t)(0x10u | (len >> 8));
        pci[1] = (uint8_t)(len & 0xFFu);
        *n1 = txdl - 2u;
        return 2u;
    }
    pci[0] = 0x10;
    pci[1] = 0;
    pci[2] = (uint8_t)(len >> 24);
    pci[3] = (uint8_t)(len >> 16);
    pci[4] = (uint8_t)(len >> 8);
    pci[5] = (uint8_t)len;
    *n1 = txdl - 6u;
    return 6u;
}

/** The frame data length of a frame that holds n bytes: as they are for classic, the next
 * valid length for FD. @param fd non-zero for CAN FD @param n the bytes it holds @return
 * the frame data length */
static uint8_t frame_len(int fd, uint32_t n) {
    return (uint8_t)(fd ? tpp_isotp_fd_len(n) : n);
}

int32_t tpp_isotp_shape_of(int fd, uint32_t txdl, uint32_t len, tpp_isotp_shape *s) {
    if (s == NULL || len == 0u || len > TPP_ISOTP_MAX_UNIT || !txdl_ok(fd, txdl)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(s, 0, sizeof *s);
    s->first_pci = (uint8_t)first_frame(fd, txdl, len, s->first, &s->first_bytes);
    const int sf = s->first_bytes == len;
    s->first_f = sf ? frame_len(fd, s->first_pci + len) : (uint8_t)txdl;
    if (sf) {
        return TPP_LINK_OK;
    }
    const uint32_t rest = len - s->first_bytes, per = txdl - 1u;
    s->cfs = (rest + per - 1u) / per;
    s->last_seq = (uint8_t)(s->cfs % 16u);
    s->last_f = frame_len(fd, 1u + rest - (s->cfs - 1u) * per);
    return TPP_LINK_OK;
}

int32_t tpp_isotp_split_begin(tpp_isotp_split *sp, int fd, uint32_t txdl,
                              const uint8_t *unit, uint32_t len) {
    if (sp == NULL || unit == NULL || len == 0u || len > TPP_ISOTP_MAX_UNIT ||
        !txdl_ok(fd, txdl)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(sp, 0, sizeof *sp);
    sp->unit = unit;
    sp->len = len;
    sp->fd = fd ? 1u : 0u;
    sp->txdl = (uint8_t)txdl;
    sp->seq = 1;
    return TPP_LINK_OK;
}

int32_t tpp_isotp_split_next(tpp_isotp_split *sp, tpp_isotp_frame *f) {
    if (sp == NULL || f == NULL || sp->unit == NULL) {
        return 0;
    }
    uint32_t used, n;
    if (!sp->started) {
        uint8_t pci[6];
        used = first_frame(sp->fd, sp->txdl, sp->len, pci, &n);
        memcpy(f->data, pci, used);
        sp->started = 1;
    } else {
        if (sp->off >= sp->len) {
            return 0;
        }
        used = 1u;
        n = sp->len - sp->off;
        if (n > sp->txdl - 1u) {
            n = sp->txdl - 1u;
        }
        f->data[0] = (uint8_t)(0x20u | sp->seq);
        sp->seq = (uint8_t)((sp->seq + 1u) & 15u);
    }
    memcpy(&f->data[used], &sp->unit[sp->off], n);
    sp->off += n;
    f->len = frame_len(sp->fd, used + n);
    if (f->len > used + n) {
        memset(&f->data[used + n], 0xCC, (uint32_t)f->len - used - n);
    }
    return 1;
}

void tpp_isotp_fc_make(uint8_t out[3], uint8_t bs, uint8_t stmin) {
    out[0] = 0x30;
    out[1] = bs;
    out[2] = stmin;
}

tpp_isotp_fc_kind tpp_isotp_fc_parse(const uint8_t *data, uint32_t len, uint8_t *bs,
                                     uint8_t *stmin_ms) {
    if (data == NULL || len < 3u) {
        return TPP_ISOTP_FC_BAD;
    }
    switch (data[0] & 0x0Fu) {
        case 0: {
            const uint8_t st = data[2];
            if (bs != NULL) {
                *bs = data[1];
            }
            if (stmin_ms != NULL) {
                *stmin_ms = st <= 127u ? st : (st >= 241u && st <= 249u ? 1u : 127u);
            }
            return TPP_ISOTP_FC_CTS;
        }
        case 1:
            return TPP_ISOTP_FC_WAIT;
        case 2:
            return TPP_ISOTP_FC_OVFLW;
        default:
            return TPP_ISOTP_FC_ABORT;
    }
}

uint32_t tpp_isotp_id_fixed(uint32_t p, uint32_t ta, uint32_t sa) {
    return (p << 26) | 0xDA0000u | (ta << 8) | sa;
}

int tpp_isotp_id_accept(uint32_t own, uint32_t peer, uint32_t id) {
    return (id & 0x03FFFFFFu) == (0xDA0000u | (own << 8) | peer);
}

uint32_t tpp_isotp_unit_size(uint32_t u, uint32_t peer_max_packet) {
    return peer_max_packet + 4u < u ? peer_max_packet + 4u : u;
}
