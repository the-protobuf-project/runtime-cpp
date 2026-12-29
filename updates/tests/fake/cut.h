// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/fake/cut.h The power cut of the fakes (docs/updates/tests.md section 3): every durable operation of the fakes is numbered; the cut fires at the one that was chosen, in one of three modes.
   BEFORE: the operation does not happen. TORN: it happens in part. AFTER: it is complete and the power goes before it returns. After a cut every fake refuses every
   operation without effect until the test restarts the device (fake_cut_restart). Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_FAKE_CUT_H_
#define TPP_UPDATES_TESTS_FAKE_CUT_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The most operations of a run that are remembered with their kind. */
#define FAKE_CUT_KINDS 8192u

/** What kind of operation an index is. */
typedef enum fake_op_kind {
    FAKE_OP_ERASE = 1,    /**< an erase of one unit of flash (torn: half cleared, the rest random) */
    FAKE_OP_PROGRAM = 2,  /**< a program of flash (torn: the first byte, half of the bytes, or all but the last) */
    FAKE_OP_BOOT = 3      /**< a call of the fake boot that changes what boots (no torn form) */
} fake_op_kind;

/** The mode of a cut. */
typedef enum fake_cut_mode {
    FAKE_CUT_NONE = 0,    /**< no cut */
    FAKE_CUT_BEFORE = 1,  /**< the operation does not happen */
    FAKE_CUT_TORN = 2,    /**< the operation happens in part; variant says how (0, 1, 2) */
    FAKE_CUT_AFTER = 3    /**< the operation is complete; the call does not return normally */
} fake_cut_mode;

/** What the operation must do. */
typedef enum fake_fate {
    FAKE_RUN = 0,   /**< as asked (an AFTER cut is applied by fake_cut_end) */
    FAKE_SKIP = 1,  /**< nothing: the power is off */
    FAKE_TEAR = 2   /**< a part of it, by variant */
} fake_fate;

/** The controller shared by the fakes of one device. */
typedef struct fake_cut {
    uint32_t count;                    /**< operations numbered so far (1 is the first) */
    uint32_t at;                       /**< the operation to cut at, 0 for none */
    uint32_t mode, variant;            /**< a fake_cut_mode and the torn variant */
    uint32_t dead;                     /**< 1 while the power is off */
    uint32_t after_pending, fired;     /**< an AFTER cut waits for the end of its operation; the cut has fired */
    uint8_t kinds[FAKE_CUT_KINDS];     /**< the kind of each operation, from index 1 */
} fake_cut;

/** Arms a cut at operation at (0: none) in mode, and restarts the numbering. */
void fake_cut_arm(fake_cut *c, uint32_t at, uint32_t mode, uint32_t variant);
/** The power comes back: dead is cleared, the numbering goes on. */
void fake_cut_restart(fake_cut *c);
/** Numbers one operation of kind and says what it must do. */
uint32_t fake_cut_op(fake_cut *c, uint32_t kind);
/** The end of an operation that ran: with an AFTER cut pending the power goes now and the result is the failure of power; else rc. */
int32_t fake_cut_end(fake_cut *c, int32_t rc);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_FAKE_CUT_H_ */
