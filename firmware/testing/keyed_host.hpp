// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/testing/keyed_host.hpp keyed_host.hpp: a host whose link is protected
 * with a key (tpp/firmware/crypto/encryption.hpp), for the tests of a protected device.
 * @ingroup fw_testing */
#ifndef TPP_FIRMWARE_TESTS_KEYED_HOST_HPP_
#define TPP_FIRMWARE_TESTS_KEYED_HOST_HPP_

#include "rig.hpp"
#include "tpp/firmware/crypto/encryption.hpp"

namespace tpp_fw_test {

/// The limits of a side with the buffer of a protected link.
consteval tpp::link::Limits Secure(tpp::link::Limits l) {
  l.secure = true;
  return l;
}

/// A host with a key.
struct KeyedHost {
  tpp::fw::LinkKey key;                           ///< Its key.
  tpp::link::Storage<Secure(kHostLimits)> store;  ///< The memory of its link.
  tpp::link::Connection conn;                     ///< Its link.
  std::optional<fwtest::v1::link::Lamp> lamp;     ///< The service.
  tpp::link::Call call;                           ///< The call in flight.
  Answer answer;                                  ///< What it got.
  bool opened = false;                            ///< The session opened.
  int refused = 0;                                ///< How often a handshake was refused.
  /// Builds the link on this end of a wire.
  bool Start(tpp::link::memory::End end) {
    tpp::link::Config c{.names = fwtest_table::kNames,
                        .schema_digest = fwtest_table::kSchemaDigest,
                        .codecs = {tpp::link::Codec::Protobuf}};
    c.security = tpp::fw::Encrypted(key);
    auto made = tpp::link::memory::Use(store, end, c);
    if (!made) {
      return false;
    }
    conn = made.value();
    lamp.emplace(fwtest::v1::link::Lamp::Use(conn, fwtest::v1::link::Lamp::Codecs{}));
    conn->on_event([this](const tpp::link::Event& e) {
      opened = opened || e.code == tpp::link::Ev::Open;
      refused += e.code == tpp::link::Ev::SecurityRefused ? 1 : 0;
    });
    return true;
  }
  /// Calls Lamp.Switch; the answer comes into answer.
  void Switch(bool on, std::uint64_t now) {
    answer = Answer{};
    auto c = lamp->Switch().Call(
        fwtest::v1::SwitchRequest{on},
        [this](const tpp::link::Outcome<fwtest::v1::State>& o) {
          answer = Answer{true, o.status, o.value.on, 0};
        },
        now);
    if (c) {
      call = std::move(c.value());
    }
  }
};

}  // namespace tpp_fw_test

#endif  // TPP_FIRMWARE_TESTS_KEYED_HOST_HPP_
