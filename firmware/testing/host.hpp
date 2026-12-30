// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/testing/host.hpp host.hpp: the computer's end of the test service, on the same Link code (role=both), over the other end of the wire in memory. @ingroup fw_testing */
#ifndef TPP_FIRMWARE_TESTS_HOST_HPP_
#define TPP_FIRMWARE_TESTS_HOST_HPP_

#include <optional>

#include "fwtest/v1/lamp.service.hpp"
#include "link/drivers/memory/memory.hpp"

namespace tpp_fw_test {

/// The sizes of the host's link: the same table, and a larger message, so that the host can send what the device must refuse.
inline constexpr tpp::link::Limits kHostLimits{.max_packet = 244,
                                               .mtu = 244,
                                               .channels = fwtest_table::kChannelsNeeded,
                                               .max_message = 64,
                                               .rx_slots = 1,
                                               .tx_slots = 1,
                                               .max_calls = 2,
                                               .handlers = fwtest_table::kHandlersNeeded,
                                               .stream_window = 0};

/// What the host knows of the last call it made.
struct Answer {
  bool done = false;                                    ///< The call has ended.
  tpp::link::Rpc status = tpp::link::Rpc::Unavailable;  ///< How it ended.
  bool on = false;                                      ///< The state of the lamp in the reply (Switch, Get, Dim).
  std::uint8_t echoed = 0;                              ///< How many bytes Echo gave back.
};

/// The host: opens its end of the wire, calls the methods of the lamp, and keeps what came back.
class Host {
 public:
  /// Opens the link over end and takes the service; false when any of it failed. The end is borrowed (Close leaves it open, so that Reopen can use it again).
  bool Start(tpp::link::memory::End end);
  /// Closes the link and opens a new one over the same end: a host that comes back. False when it failed.
  bool Reopen();
  /// Runs the link at time now; returns when to come back (UINT64_MAX: only an event).
  std::uint64_t pump(std::uint64_t now) const {
    return conn_.pump(now);
  }
  /// Calls Switch. The reply lands in answer. WouldBlock or NotOpen when it cannot go yet.
  tpp::link::Status switch_lamp(bool on, std::uint64_t now);
  /// Calls Get.
  tpp::link::Status get(std::uint64_t now);
  /// Calls Dim, a method that the application of the tests does not have.
  tpp::link::Status dim(std::uint32_t percent, std::uint64_t now);
  /// Calls Echo with size bytes.
  tpp::link::Status echo(std::uint8_t size, std::uint64_t now);
  /// Calls an id that is not in the table: the link refuses it before anything is sent (UnknownId).
  tpp::link::Status call_unknown_id(std::uint64_t now);
  /// Calls Switch with bytes that are not a SwitchRequest (an Echo payload sent to the id of Switch): the device cannot decode it.
  tpp::link::Status call_malformed(std::uint64_t now);
  /// Closes the link; the wire end goes with it.
  void Close() {
    conn_.close();
  }
  /// The connection, for a test that looks at the link.
  const tpp::link::Connection& conn() const {
    return conn_;
  }
  Answer answer;        ///< What the last call got.
  bool opened = false;  ///< The session was opened (Ev::Open was seen).

 private:
  /// Keeps what a call ended with.
  void Take(const tpp::link::Outcome<fwtest::v1::State>& o);
  tpp::link::memory::End end_;                     ///< The end of the wire.
  tpp::link::Storage<kHostLimits> store_;          ///< All the memory of the host's link.
  tpp::link::Connection conn_;                     ///< The link.
  std::optional<fwtest::v1::link::Lamp> service_;  ///< The service on the link.
  tpp::link::Call call_;                           ///< The call in flight; dropping it would cancel the call, so it is kept until done.
};

}  // namespace tpp_fw_test

#endif  // TPP_FIRMWARE_TESTS_HOST_HPP_
