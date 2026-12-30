// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/posix/posix.h
 * What the posix port offers beyond os.h: the descriptor of a signal, so that a loop can
 * poll it together with its own descriptors (sockets, a tty). Only for code that is built
 * for a posix system, such as the drivers of a computer.
 * @ingroup link_os */
#ifndef TPP_LINK_PLATFORMS_OS_POSIX_POSIX_H_
#define TPP_LINK_PLATFORMS_OS_POSIX_POSIX_H_

#include "link/platforms/os/os.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * The descriptor that becomes readable (POLLIN) while a wake is kept, or -1 for a NULL, a
 * zeroed or a deinitialised signal. It is the port's own: poll it, never read, write or
 * close it; tpp_os_signal_wait is what clears it. Valid until deinit.
 * @param s the signal @return the read end of its pipe, or -1
 */
int tpp_os_posix_signal_fd(const tpp_os_signal *s);

/**
 * Sleeps in one poll on fd and on the signal: until fd is readable (or has an error to
 * report), or the signal is woken, or timeout_ms passed (below 0: for ever; 0: do not
 * wait). 1 when fd is ready or the signal was woken (a wake that ended the wait is taken
 * out, as tpp_os_signal_wait does; one that came before the call is met at once), 0 when
 * the time came, -1 on a failure of poll (errno; EINTR is a failure like another). A
 * NULL, zeroed or deinitialised signal is no signal: only fd is polled. The signal is the
 * application's and its owner is the caller's task; any other task or a signal handler
 * may wake it.
 * @param fd the descriptor to poll for reading @param s the application's signal, or NULL
 * @param timeout_ms the most milliseconds to wait (below 0: for ever) @return 1, 0 or -1
 * as above
 */
int tpp_os_posix_poll(int fd, tpp_os_signal *s, int timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_OS_POSIX_POSIX_H_ */
