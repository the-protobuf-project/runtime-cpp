/**
 * @file nonce.h
 * The nonce source of the host drivers (spec.md section 8.1: "Random if the platform can"). A host can: the value comes from the operating
 * system's generator (getentropy, on macOS and Linux). The function has the type of tpp_link_config.nonce, so a factory hands it to the core, which
 * asks it for the first handshake of a conn and for every restart. No allocation, no globals, no state: any thread may call it.
 */
#ifndef TPP_HOST_NONCE_NONCE_H_
#define TPP_HOST_NONCE_NONCE_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Four fresh bytes of the operating system's random generator, never 0. user is not used. Returns 0 only when the generator refuses eight times in a row,
 * which no supported system does: that is "no nonce", and the conn's first step then answers IO and asks again on the next step.
 */
uint32_t tpp_host_nonce(void *user);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_NONCE_NONCE_H_ */
