/* The nonce source of the host drivers: the operating system's generator; see nonce.h. */
#define _DEFAULT_SOURCE 1 /* getentropy of glibc and musl; the file is built as strict C11 */
#include "link/drivers/shared/nonce.h"

#include <sys/random.h> /* getentropy: macOS 10.12, glibc 2.25, musl 1.1.20 */

uint32_t tpp_host_nonce(void *user) {
    (void)user;
    for (uint32_t tries = 0u; tries < 8u; tries++) {
        uint32_t n = 0u;
        if (getentropy(&n, sizeof n) == 0 && n != 0u) {
            return n;
        }
    }
    return 0u;
}
