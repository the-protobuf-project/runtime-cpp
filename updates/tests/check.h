// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/check.h The checks of the C tests of updates: a failed check
 * prints its line and counts; the test returns the count. Not shipped.
 * @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_CHECK_H_
#define TPP_UPDATES_TESTS_CHECK_H_

#include <stdio.h>

/** The failed checks so far. */
static int check_failures;

/** Prints a failed condition with its place and counts it. */
static inline void check_fail(const char *file, int line, const char *text) {
    printf("FAIL %s line %d: %s\n", file, line, text);
    check_failures++;
}

/** Counts and prints a failed condition with its line. */
#define CHECK(c) ((c) ? (void)0 : check_fail(__FILE__, __LINE__, #c))

/** Prints the verdict of a test named name and gives the exit status. */
#define CHECK_RESULT(name)                                            \
    (printf("%s: %s\n", name, check_failures == 0 ? "PASS" : "FAIL"), \
     check_failures == 0 ? 0 : 1)

#endif /* TPP_UPDATES_TESTS_CHECK_H_ */
