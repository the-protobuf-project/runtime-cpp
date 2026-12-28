/* The checks of the C tests of updates: a failed check prints its line and counts; the test returns the count. Not shipped. */
#ifndef TPP_UPDATES_TESTS_CHECK_H_
#define TPP_UPDATES_TESTS_CHECK_H_

#include <stdio.h>

/** The failed checks so far. */
static int check_failures;

/** Counts and prints a failed condition with its line. */
#define CHECK(c)                                                       \
    do {                                                               \
        if (!(c)) {                                                    \
            printf("FAIL %s line %d: %s\n", __FILE__, __LINE__, #c);   \
            check_failures++;                                          \
        }                                                              \
    } while (0)

/** Prints the verdict of a test named name and gives the exit status. */
#define CHECK_RESULT(name) (printf("%s: %s\n", name, check_failures == 0 ? "PASS" : "FAIL"), check_failures == 0 ? 0 : 1)

#endif /* TPP_UPDATES_TESTS_CHECK_H_ */
