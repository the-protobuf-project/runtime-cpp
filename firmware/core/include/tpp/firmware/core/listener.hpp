// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/include/tpp/firmware/core/listener.hpp listener.hpp: what a
 * service of the library itself (the standard device service) hears from the runner: its
 * own posted records, the events of the link, and each round. A program with no such
 * service sets no listener and links none of it. @ingroup fw_core */
#ifndef TPP_FIRMWARE_LISTENER_HPP_
#define TPP_FIRMWARE_LISTENER_HPP_

#include <cstdint>

#include "tpp/firmware/common/hook.hpp"
#include "tpp/link.hpp"

namespace tpp::fw {

/// The bit of Record::what (beside kLibraryRecord) that says the record is for the
/// listener and not for a watched button.
inline constexpr std::uint32_t kListenerRecord = 0x40000000u;

/// What the runner tells one service of the library (Runner::listen). Every call comes on
/// the runner's task, in every life state, Safe too.
class RunnerListener {
 public:
  /// A record with the bit kListenerRecord was posted. @param record the record
  virtual void record(const Record& record) = 0;
  /// The Connection raised an event; the life of the device has moved already.
  /// @param event the event
  virtual void link_event(const link::Event& event) = 0;
  /// One round, after the posted records and the alarms and before the link is pumped:
  /// does what is due at now. @param now the time now, in ms
  virtual void round(std::uint64_t now) = 0;
  /// When round must run again (UINT64_MAX: only after something from outside). Asked
  /// after the pump, so it sees what a handler has just asked for. @return when round
  /// must run again
  virtual std::uint64_t next() const = 0;
  /// The device restarts now, whoever asked for it: puts what the service itself drives
  /// at its safe level.
  virtual void stopping() = 0;

 protected:
  /// A listener is not deleted through this type.
  ~RunnerListener() = default;
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_LISTENER_HPP_
