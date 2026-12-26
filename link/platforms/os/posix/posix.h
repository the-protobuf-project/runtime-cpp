/**
 * @file posix.h
 * What the posix port offers beyond os.h: the descriptor of a signal, so that a loop can poll it together with its own descriptors
 * (sockets, a tty). Only for code that is built for a posix system, such as the drivers of a computer.
 */
#ifndef TPP_LINK_PLATFORMS_OS_POSIX_POSIX_H_
#define TPP_LINK_PLATFORMS_OS_POSIX_POSIX_H_

#include "link/platforms/os/os.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * The descriptor that becomes readable (POLLIN) while a wake is kept, or -1 for a NULL, a zeroed or a deinitialised signal. It is the
 * port's own: poll it, never read, write or close it; tpp_os_signal_wait is what clears it. Valid until deinit.
 */
int tpp_os_posix_signal_fd(const tpp_os_signal *s);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_OS_POSIX_POSIX_H_ */
