// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/include/tpp/ctl/key.hpp key.hpp: the key of a device with
 * encryption, for the client. It comes from a file and is never on the command line,
 * where other programs of the computer could read it, and it is never printed.
 * @ingroup fw_ctl */
#ifndef TPP_CTL_KEY_HPP_
#define TPP_CTL_KEY_HPP_

#include <cstdint>
#include <string>

#include "link/drivers/serial/serial.hpp"
#if TPP_CTL_ENCRYPTION
#include "tpp/firmware/crypto/encryption.hpp"
#endif

namespace tpp::ctl {

/// What the command line says about a key.
struct Key {
  bool given = false;  ///< There is a --key-file.
  /// The number of the key: the device has the same one in config/encryption.ini, or in
  /// the block encryption: of its firmware file.
  std::uint32_t id = 1;
  std::uint8_t bytes[32]{};  ///< The key.
};

/// Reads the file at path: 64 hex digits, as "fw key new" writes them, and the end of the
/// line. Returns "", or what is wrong; that never has a part of the file in it.
/// @param path the path of the key file @param key receives the key @return an empty
/// string, or what is wrong
std::string ReadKey(const char* path, Key& key);

/// Opens the port with a plain link, or with one that the key protects. Never a plain one
/// when a key is given. config, port and key must outlive the link. @param port the
/// serial port @param config the configuration of the link @param key the key, or an
/// empty one for a plain link @param os_error receives the error number of a failed open
/// @return the connection, or the error
template <link::Limits kPlain>
link::Result<link::Connection> Open(const char* port, link::Config config, const Key& key,
                                    int& os_error) {
  const link::serial::Options options{.os_error = &os_error};
#if TPP_CTL_ENCRYPTION
  if (key.given) {
    static constexpr link::Limits kSecure = [] {
      link::Limits l = kPlain;
      l.secure = true;
      return l;
    }();
    static link::Storage<kSecure> store;
    static fw::LinkKey link_key;
    link_key = {.id = key.id, .bytes = key.bytes};
    config.security = fw::Encrypted(link_key);
    return link::serial::Connect(store, port, config, options);
  }
#endif
  if (key.given) {
    return link::Status(link::Status::Unsupported);  // ReadKey has said why
  }
  static link::Storage<kPlain> store;
  return link::serial::Connect(store, port, config, options);
}

}  // namespace tpp::ctl

#endif  // TPP_CTL_KEY_HPP_
