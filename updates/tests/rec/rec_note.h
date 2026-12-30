// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/rec/rec_note.h What rec.c and rec_hooks.c share: the number of
 * each recorded function, the note of one call, and the wrapping of the crypto, clock and
 * hooks tables. Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_REC_NOTE_H_
#define TPP_UPDATES_TESTS_REC_NOTE_H_

#include <stdint.h>

#include "updates/tests/rec/rec.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The number of each function of the six tables, as a call is noted. */
enum {
    B_INFO = 1,
    B_MARK,
    B_CONFIRM,
    B_ROLLBACK,
    B_CANCEL,
    B_REBOOT,
    S_INFO,
    S_BEGIN,
    S_WRITE,
    S_SYNC,
    S_TAG,
    S_READ,
    S_FINISH,
    S_ERASE,
    T_APPEND,
    T_READ,
    T_BLOB_W,
    T_BLOB_R,
    C_CTX,
    C_START,
    C_UPDATE,
    C_FINISH,
    C_VERIFY,
    K_NOW,
    H_PRE,
    H_HEALTH,
    H_AWAKE,
    H_BEFORE,
    H_RECORD
};

/** Notes one call of function fn with its two main arguments: keeps the first REC_KEPT,
 * and folds every call into the hash of the run (FNV-1a). */
void rec_note(uint32_t fn, uint32_t a, uint32_t b);
/** Replaces the crypto, clock and hooks tables of c with the recording ones (rec_wrap
 * does the other three). */
void rec_wrap_hooks(tpp_updates_config *c);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_REC_NOTE_H_ */
