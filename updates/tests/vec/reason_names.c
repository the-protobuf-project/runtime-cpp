// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/vec/reason_names.c The names of the reasons; see reason_names.h.
 * @ingroup updates_tests */
#include "updates/tests/vec/reason_names.h"

#include <stddef.h>

static const char *const kNames[] = {"ACCEPTED",
                                     "BUSY",
                                     "BATTERY_LOW",
                                     "ATTEMPT_ACTIVE",
                                     "TRIAL_PENDING",
                                     "TOO_MANY_FAILURES",
                                     "BAD_MANIFEST",
                                     "BAD_SIGNATURE",
                                     "UNKNOWN_KEY",
                                     "WRONG_PRODUCT",
                                     "WRONG_HARDWARE",
                                     "WRONG_AUDIENCE",
                                     "UNSUPPORTED_TARGET",
                                     "TOO_LARGE",
                                     "DOWNGRADE",
                                     "SECURITY_VERSION_LOW",
                                     "MIN_VERSION",
                                     "UNSUPPORTED_ALG",
                                     "UNSUPPORTED_PLATFORM",
                                     "SAME_IMAGE",
                                     "CANCELLED",
                                     "DIGEST_MISMATCH",
                                     "SIGNATURE_RECHECK",
                                     "SLOT_ERROR",
                                     "PLATFORM_REJECTED",
                                     "STORE_ERROR",
                                     "BOOT_ERROR"};

/** The name of a reason, or "?" for a number that has none. */
const char *reason_name(uint32_t reason) {
    if (reason < sizeof kNames / sizeof kNames[0]) {
        return kNames[reason];
    }
    switch (reason) {
        case 30:
            return "TRIAL_RESET";
        case 31:
            return "HEALTH_FAILED";
        case 32:
            return "CONFIRM_TIMEOUT";
        case 33:
            return "HOST_ROLLBACK";
        case 34:
            return "NOT_SWITCHED";
        case 35:
            return "VERSION_MISMATCH";
        default:
            return "?";
    }
}
