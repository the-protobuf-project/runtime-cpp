// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/include/tpp/firmware/core/runner_state.hpp runner_state.hpp: the
 * state of the runner (runner.hpp), its sizes and its data members, in the private base
 * class that Runner derives from; the members are those of the runner and keep their
 * order. @ingroup fw_core */
#ifndef TPP_FIRMWARE_RUNNER_STATE_HPP_
#define TPP_FIRMWARE_RUNNER_STATE_HPP_

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

#include "link/drivers/conn/conn.hpp"
#include "link/drivers/shared/handover.h"
#include "link/platforms/os/os.h"
#include "tpp/firmware/core/alarms.hpp"
#include "tpp/firmware/core/claim_gate.hpp"
#include "tpp/firmware/core/holds.hpp"
#include "tpp/firmware/common/hook.hpp"
#include "tpp/firmware/health/life.hpp"
#include "tpp/firmware/core/listener.hpp"
#include "tpp/firmware/health/retained.hpp"
#include "tpp/firmware/core/runner_types.hpp"
#include "tpp/firmware/parts/wiring.hpp"

namespace tpp::fw {

/// The state of the runner: the private base of Runner, which alone uses it. Not
/// copyable: it holds atomics.
class RunnerState {
 public:
  static constexpr std::size_t kMaxParts = 8;    ///< Parts that can be added.
  static constexpr std::size_t kMaxWatches = 4;  ///< Buttons that can be watched.
  /// Records that can wait in the queue (a power of two).
  static constexpr std::uint32_t kPostSlots = 8;

 protected:
  /// Takes the times of the runner. @param options the times of the runner
  explicit RunnerState(const RunnerOptions& options) : opt_(options) {}

  RunnerOptions opt_;                 ///< The times.
  std::span<const Wire> wiring_;      ///< The wiring table.
  Part* parts_[kMaxParts]{};          ///< The parts to start.
  std::size_t nparts_ = 0;            ///< How many parts.
  ButtonWatch watches_[kMaxWatches];  ///< The watched buttons.
  std::size_t nwatches_ = 0;          ///< How many.
  AlarmTable alarms_;                 ///< The alarms.
  /// The hold times of the outputs (max_hold_ms): no alarm.
  Holds holds_;
  LifeMachine life_;       ///< The life of the device.
  CrashLoop crash_;        ///< The crash loop rule over the retained block.
  BootInfo boot_info_;     ///< What Boot learned.
  link::Connection conn_;  ///< The link to pump.
  Hook<std::uint64_t> start_ /**< Called on leaving Check. */,
      up_ /**< Called when the session opens. */,
      lost_;  ///< Called when the session is lost.
  /// Called for each posted record of the application.
  Hook<const Record&> record_;
  /// The claim, or null when it is off.
  ClaimGate* gate_ = nullptr;
  /// The session is open, in whatever state the device is.
  bool session_ = false;
  /// The service of the library that listens, or null.
  RunnerListener* listener_ = nullptr;
  /// The queue of posted records: many producers, this task the consumer.
  tpp_link_handover queue_{};
  /// Its memory (32 bytes a slot is more than the queue needs).
  alignas(8) unsigned char queue_mem_[kPostSlots * 32]{};
  /// Records put.
  std::atomic<std::uint64_t> posted_{0};
  /// Records taken.
  std::uint64_t taken_ = 0;
  /// Records a full queue dropped.
  std::atomic<std::uint32_t> dropped_{0};
  /// The drops after which the buttons were looked at.
  std::uint32_t drops_seen_ = 0;
  /// What run() sleeps on when the transport has no wait.
  tpp_os_signal signal_{};
  bool signal_ok_ = false /**< The signal was made. */,
       queue_ok_ = false;  ///< The queue was made.
  /// True asks run() to end.
  std::atomic<bool> stop_{false};
  /// Rounds done.
  std::atomic<std::uint64_t> rounds_{0};
  std::uint64_t now_ = 0 /**< The time of the last round. */,
                gap_ = 0;  ///< The time between the last two rounds.
  std::uint64_t healthy_at_ = UINT64_MAX /**< When the crash count is cleared. */,
                /// When the outputs that need the link go safe after a lost link.
      safe_at_ = UINT64_MAX;
  std::uint64_t ping_at_ = UINT64_MAX /**< When the next PING is due (only while an output
                                         is away from safe). */
      ,
                /// When Safe tries one restart.
      retry_at_ = UINT64_MAX;
  bool booted_ = false /**< boot() ran. */,
       restarting_ = false;  ///< restart() was called: nothing runs any more.
  bool posts_expected_ = false /**< Records may come from outside. */,
       wd_stuck_ = false;  ///< The watchdog cannot be stopped, so waits are cut short.
  bool ping_busy_ = false /**< A PING is in flight. */,
       check_peer_ = false;  ///< PING whenever a session is open.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_RUNNER_STATE_HPP_
