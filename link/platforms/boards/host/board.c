// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/host/board.c The board "host": the nonce source over
 * /dev/urandom, and no UARTs; see board.h. @ingroup link_boards */
/// Asks the C library for the interfaces of POSIX.1-2008.
#define _POSIX_C_SOURCE                                                              \
    200809L /* open flags and read: the file is built as strict C11.                 \
               NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp): the \
               name is that of POSIX */
#include "board.h"

#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <unistd.h>

/** The generator. The tests build this file again with another path to make the source
 * fail; nothing else defines it. */
#ifndef TPP_BOARD_HOST_RANDOM
#define TPP_BOARD_HOST_RANDOM "/dev/urandom"
#endif

const tpp_board_uart tpp_board_uarts[1] = {
    {-1, -1, -1, 0u}}; /* never used: the count is 0 */
const uint32_t tpp_board_uart_count = 0u;

/** Reads four bytes from the generator; 1 when it gave all of them. The descriptor is
 * closed on every path. @param buf receives the bytes @return 1 when it gave all four,
 * else 0 */
static int read_four(uint8_t buf[4]) {
    int fd;
    do {
        fd = open(TPP_BOARD_HOST_RANDOM, O_RDONLY | O_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0) {
        return 0;
    }
    size_t got = 0u;
    while (got < 4u) {
        const ssize_t n = read(fd, buf + got, 4u - got);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            break;
        }
        got += (size_t)n;
    }
    (void)close(fd);
    return got == 4u;
}

uint32_t tpp_board_nonce(void *user) {
    (void)user;
    for (uint32_t tries = 0u; tries < 8u; tries++) {
        uint8_t b[4];
        if (read_four(b)) {
            const uint32_t n = (uint32_t)b[0] | (uint32_t)b[1] << 8 |
                               (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
            if (n != 0u) {
                return n;
            }
        }
    }
    return 0u;
}
