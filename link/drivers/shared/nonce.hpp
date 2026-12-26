/**
 * @file nonce.hpp
 * The nonce source of the host drivers for the C++ factories: the same operating system's generator as nonce.h, with the type of Config::nonce.
 * A host driver (udp.hpp, serial.hpp, memory.hpp) hands it to detail::Make as its default; the conn layer (link/drivers/conn) never names it.
 */
#ifndef TPP_HOST_NONCE_NONCE_HPP_
#define TPP_HOST_NONCE_NONCE_HPP_

#include <cstdint>

#include "link/drivers/shared/nonce.h"

namespace tpp::link::detail {

/** The nonce source of a host driver whose Config gives none: tpp_host_nonce, the operating system's generator, for the first handshake and every restart. */
inline std::uint32_t HostNonce() { return tpp_host_nonce(nullptr); }

}  // namespace tpp::link::detail

#endif  // TPP_HOST_NONCE_NONCE_HPP_
