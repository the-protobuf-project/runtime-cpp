/**
 * @file connect.h
 * The factories of the serial driver (api.md section 1.4): connect opens a tty device by its path, makes it raw and non-blocking, and owns it; use
 * borrows an open descriptor of a tty (a pty master, a UART) and never closes it or changes its modes. The facts stated are ORDERED only, so Link
 * frames the byte stream (the Limits of a C++ link need stream = true). The unit size stated is options->mtu (default TPP_HOST_PTY_DEFAULT_MTU, which
 * is also the largest config->mtu): a unit size outside 20..65535, a config->mtu above it, or a required bit the line lacks (RELIABLE) is UNSUPPORTED.
 * The nonce source is config->nonce, or the board's source (TPP_BOARD_NONCE of its board.h: on a computer the operating system's generator) when the configuration gives none.
 */
#ifndef TPP_LINK_SERIAL_CONNECT_H_
#define TPP_LINK_SERIAL_CONNECT_H_

#include <stdint.h>

#include "link/drivers/conn/conn.h"
#include "link/drivers/serial/pty.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What the application chooses for a serial line. NULL options are the defaults. Write TPP_LINK_HEAD(tpp_link_serial_options) first. */
typedef struct tpp_link_serial_options {
    uint32_t struct_size, abi_version;   /* sizeof and TPP_LINK_ABI_VERSION, written by the caller */
    uint32_t mtu, reserved;              /* the unit size stated, 0 = TPP_HOST_PTY_DEFAULT_MTU; zero */
    uint32_t *missing;                   /* NULL, or receives the TPP_LINK_T_* bits that were required and are missing (0 otherwise) */
    int *os_error;                       /* NULL, or receives errno when the result is TPP_LINK_E_IO */
} tpp_link_serial_options;

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_serial_options) == 32, "serial options are 32 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_serial_options) == 24, "serial options are 24 bytes on 32 bits");
#endif

/**
 * Open the tty device at path, raw and non-blocking, and join it to a link in memory. The conn owns the descriptor.
 * OK; INVALID_ARGUMENT (null, bad configuration, memory not aligned); ABI_MISMATCH; BUFFER_TOO_SMALL; UNSUPPORTED; IO (the device cannot be opened or
 * set up: options->os_error gets errno). On any failure nothing stays open and conn is zeroed.
 */
int32_t tpp_link_serial_connect(tpp_link_conn *conn, const char *path, const tpp_link_serial_options *options, const tpp_link_config *config, void *memory,
                                uint32_t memory_len);

/** As connect, over an open non-blocking tty descriptor of the caller's (else INVALID_ARGUMENT). The conn never closes it. */
int32_t tpp_link_serial_use(tpp_link_conn *conn, int fd, const tpp_link_serial_options *options, const tpp_link_config *config, void *memory,
                            uint32_t memory_len);

/** The transport half of the factories, for the C++ ones (see tpp_link_udp_attach): path non-NULL opens and owns, else fd is borrowed. conn->line must be set. */
int32_t tpp_link_serial_attach(tpp_link_conn *conn, const char *path, int fd, const tpp_link_serial_options *options);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_SERIAL_CONNECT_H_ */
