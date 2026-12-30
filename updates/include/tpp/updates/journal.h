// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/include/tpp/updates/journal.h
 * The record of the journal and of the history: 96 bytes, little endian, a CRC-32 over
 * the first 92 (docs/updates/journal.md section 2). The CRC finds torn writes and other
 * accidents; it is NOT protection against an attacker, who can compute it: the record is
 * neither signed nor encrypted. The functions here are pure: they read and write bytes.
 * @ingroup updates_api */
#ifndef TPP_UPDATES_JOURNAL_H_
#define TPP_UPDATES_JOURNAL_H_

#include <stdint.h>

#include "tpp/updates/codes.h"
#include "tpp/updates/manifest.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Bytes of a record (a cell of the store): a multiple of 16, so that flash encryption
 * can write it whole. */
#define TPP_UPDATES_RECORD_BYTES 96u
/** The layout that this code writes. Layout 0 is no layout; a layout above 1 is read by
 * the same fields. */
#define TPP_UPDATES_RECORD_LAYOUT 1u
/** Bit 8 of the flags of a SWITCHING record: the restart after SWITCHING was already
 * tried once (states.md section 4, row 2). */
#define TPP_UPDATES_FLAG_RESTART_TRIED 0x100u
/** Mask of the flags that hold the tpp_updates_reset of a ROLLED_BACK record (bits 0 to
 * 7). */
#define TPP_UPDATES_FLAG_RESET_MASK 0xFFu

/** What a cell of 96 bytes is. */
typedef enum tpp_updates_cell {
    /// the first four bytes are not the magic UPJR (an erased cell, any other value): no
    /// record here
    TPP_UPDATES_CELL_EMPTY = 0,
    /// the magic is right and the CRC is not, or the layout is 0: the reader skips it
    TPP_UPDATES_CELL_TORN = 1,
    TPP_UPDATES_CELL_VALID = 2 /**< the magic and the CRC are right */
} tpp_updates_cell;

/** A record by its fields. */
typedef struct tpp_updates_record {
    /// rises by 1 with every record of a log; compared modulo 2^32
    /// (tpp_updates_seq_newer)
    uint32_t seq;
    uint32_t attempt_id; /**< of the attempt */
    /** @{ */ uint8_t layout, state, reason, slot; /**< 1; a tpp_updates_state (2 to 10); a tpp_updates_reason; the slot that this attempt writes */ /** @} */
    /// durable bytes of the image: a multiple of the erase unit, or the size
    uint32_t offset;
    uint32_t size;                    /**< image_size of the manifest */
    uint8_t image_digest[32];         /**< from the manifest */
    tpp_updates_version to_version;   /**< the version of the image offered */
    tpp_updates_version from_version; /**< the version that ran when the attempt began */
    uint32_t security_version;        /**< of the attempt */
    /// seconds since boot when the record was written; for the history only
    uint32_t uptime_s;
    /// bits 0 to 7 the reset reason of a ROLLED_BACK record; bit 8
    /// TPP_UPDATES_FLAG_RESTART_TRIED
    uint32_t flags;
    uint32_t security_floor; /**< the floor valid after this record */
    /// the first 4 bytes of the platform's identity of the image in the target slot, from
    /// READY on, else 0
    uint8_t image_tag[4];
} tpp_updates_record;

/** CRC-32/ISO-HDLC (polynomial 0x04C11DB7, init and xorout 0xFFFFFFFF, reflected: the CRC
 * of spec.md 4.3). The check value of "123456789" is 0xCBF43926. @param data the bytes
 * @param len their count @return the CRC-32 */
uint32_t tpp_updates_crc32(const uint8_t *data, uint32_t len);
/** Writes r as a cell: the magic UPJR, the fields, the CRC. @param r the record
 * @param cell receives the 96-byte cell */
void tpp_updates_record_encode(const tpp_updates_record *r, uint8_t cell[96]);
/** Reads a cell: a tpp_updates_cell. out is filled only for TPP_UPDATES_CELL_VALID
 * (whatever its layout, state and reason). @param cell the 96-byte cell @param out
 * receives the record of a valid cell @return a tpp_updates_cell */
uint32_t tpp_updates_record_decode(const uint8_t cell[96], tpp_updates_record *out);
/** The state and reason that the core works with for a valid record: a state outside 2 to
 * 10 is FAILED with STORE_ERROR, every other as written. @param r a valid record
 * @param state receives the state @param reason receives the reason */
void tpp_updates_record_effective(const tpp_updates_record *r, uint32_t *state,
                                  uint32_t *reason);
/** Which seq is newer, modulo 2^32 with half the range as the window: 1 when a is newer,
 * -1 when b is, 0 for equal numbers and for a difference of exactly 2^31. @param a one
 * seq @param b the other @return 1 when a is newer, -1 when b is, else 0 */
int32_t tpp_updates_seq_newer(uint32_t a, uint32_t b);

/** Reads the cell that is index places behind the newest of a log into cell (the order of
 * the store). OK, or NOT_FOUND past the oldest. */
typedef int32_t (*tpp_updates_cell_reader)(void *ctx, uint32_t index, uint8_t cell[96]);
/**
 * The newest valid record of a log: the valid cell that is newer than every other valid
 cell (two cells of identical bytes count as one). Returns OK with the record
 * and the index of its first cell; NOT_FOUND when no cell is valid; CORRUPT when no cell
 is newer than all the others (equal seq and other bytes, a difference of
 * exactly 2^31, a cycle of three): the log is damaged and is read as having no record
 (journal.md section 2). Reads at most max_cells cells, twice each.
 @param read reads one cell of the log @param ctx passed to read @param max_cells the most
 cells to read @param out receives the record @param index receives the index of its first
 cell @return the newest valid record of a log */
int32_t tpp_updates_log_newest(tpp_updates_cell_reader read, void *ctx,
                               uint32_t max_cells, tpp_updates_record *out,
                               uint32_t *index);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_JOURNAL_H_ */
