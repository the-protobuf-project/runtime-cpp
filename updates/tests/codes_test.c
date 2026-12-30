// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/codes_test.c The numbers of updates/codes.h equal those of Link's
 * codes.h where the meaning is the same: updates depends on link, never the reverse, and
 * its headers stand alone. @ingroup updates_tests */
#include <stdio.h>

#include "tpp/link/codes.h"
#include "tpp/updates/codes.h"

_Static_assert(TPP_UPDATES_OK == TPP_LINK_OK, "OK");
_Static_assert(TPP_UPDATES_E_WOULD_BLOCK == TPP_LINK_E_WOULD_BLOCK, "WOULD_BLOCK");
_Static_assert(TPP_UPDATES_E_INVALID_ARGUMENT == TPP_LINK_E_INVALID_ARGUMENT,
               "INVALID_ARGUMENT");
_Static_assert(TPP_UPDATES_E_BAD_STATE == TPP_LINK_E_BAD_STATE, "BAD_STATE");
_Static_assert(TPP_UPDATES_E_NOT_FOUND == TPP_LINK_E_NOT_FOUND, "NOT_FOUND");
_Static_assert(TPP_UPDATES_E_UNSUPPORTED == TPP_LINK_E_UNSUPPORTED, "UNSUPPORTED");
_Static_assert(TPP_UPDATES_E_IO == TPP_LINK_E_IO, "IO");
_Static_assert(TPP_UPDATES_ALIGN == TPP_LINK_ALIGN,
               "the alignment of the memory the caller gives");

/** The checks are the static asserts above: running it only says so. */
int main(void) {
    puts("codes_test: the numbers agree with link/codes.h");
    return 0;
}
