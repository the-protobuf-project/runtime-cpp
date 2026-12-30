// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/include/tpp/firmware/core/runner_inline.hpp runner_inline.hpp: the
 * bodies of the small members of the runner (runner_class.hpp): the setters, the getters,
 * the alarms and the posts. runner.hpp includes it after runner_class.hpp; it is
 * documented there.
 * @ingroup fw_core */
#ifndef TPP_FIRMWARE_RUNNER_INLINE_HPP_
#define TPP_FIRMWARE_RUNNER_INLINE_HPP_

#include "tpp/firmware/core/runner_class.hpp"

namespace tpp::fw {

// A Hook is three pointers, trivially copyable: it is passed by value, as a callable is.
// Each suppression of passedByValue below is for that reason (a range is not honoured by
// the Cppcheck of Ubuntu's packages, so each line has its own).

/// The definition of Runner::on_start (documented in runner.hpp).
// cppcheck-suppress passedByValue
inline void Runner::on_start(Hook<std::uint64_t> hook) {
  start_ = hook;
}

/// The definition of Runner::on_link_up (documented in runner.hpp).
// cppcheck-suppress passedByValue
inline void Runner::on_link_up(Hook<std::uint64_t> hook) {
  up_ = hook;
}

/// The definition of Runner::on_link_lost (documented in runner.hpp).
// cppcheck-suppress passedByValue
inline void Runner::on_link_lost(Hook<std::uint64_t> hook) {
  lost_ = hook;
}

/// The definition of Runner::on_record (documented in runner.hpp).
// cppcheck-suppress passedByValue
inline void Runner::on_record(Hook<const Record&> hook) {
  record_ = hook;
}

/// The definition of Runner::claim_by (documented in runner.hpp).
inline void Runner::claim_by(ClaimGate& gate) {
  gate_ = &gate;
}

/// The definition of Runner::expect_posts (documented in runner.hpp).
inline void Runner::expect_posts(bool on) {
  posts_expected_ = on;
}

/// The definition of Runner::listen (documented in runner.hpp).
inline void Runner::listen(RunnerListener& listener) {
  listener_ = &listener;
}

/// The definition of Runner::check_peer (documented in runner.hpp).
inline void Runner::check_peer(bool on) {
  check_peer_ = on;
}

/// The definition of Runner::options (documented in runner.hpp).
inline const RunnerOptions& Runner::options() const {
  return opt_;
}

/// The definition of Runner::life (documented in runner.hpp).
inline Life Runner::life() const {
  return life_.state();
}

/// The definition of Runner::machine (documented in runner.hpp).
inline const LifeMachine& Runner::machine() const {
  return life_;
}

/// The definition of Runner::serving (documented in runner.hpp).
inline bool Runner::serving() const {
  return life_.state() == Life::Running;
}

/// The definition of Runner::needs_owner (documented in runner.hpp).
inline bool Runner::needs_owner() const {
  return gate_ != nullptr && !gate_->claimed();
}

/// The definition of Runner::boot_info (documented in runner.hpp).
inline const BootInfo& Runner::boot_info() const {
  return boot_info_;
}

/// The definition of Runner::once (documented in runner.hpp).
template <class F>
inline link::Result<AlarmId> Runner::once(std::uint64_t when, const F& f) {
  return alarms_.set(when, 0, f);
}

/// The definition of Runner::every (documented in runner.hpp).
template <class F>
inline link::Result<AlarmId> Runner::every(std::uint64_t period, const F& f) {
  return period == 0 ? link::Result<AlarmId>(link::Status::InvalidArgument)
                     : alarms_.set(now_ + period, period, f);
}

/// The definition of Runner::cancel (documented in runner.hpp).
inline link::Status Runner::cancel(AlarmId id) {
  return alarms_.cancel(id);
}

/// The definition of Runner::now (documented in runner.hpp).
inline std::uint64_t Runner::now() const {
  return now_;
}

/// The definition of Runner::post (documented in runner.hpp).
inline link::Status Runner::post(const Record& record) {
  return put(record, false);
}

/// The definition of Runner::post_from_isr (documented in runner.hpp).
inline link::Status Runner::post_from_isr(const Record& record) {
  return put(record, true);
}

/// The definition of Runner::dropped_posts (documented in runner.hpp).
inline std::uint32_t Runner::dropped_posts() const {
  return dropped_.load(std::memory_order_relaxed);
}

/// The definition of Runner::rounds (documented in runner.hpp).
inline std::uint64_t Runner::rounds() const {
  return rounds_.load(std::memory_order_relaxed);
}

/// The definition of Runner::app_runs (documented in runner.hpp).
inline bool Runner::app_runs() const {
  return life_.state() != Life::Safe && life_.state() != Life::Unclaimed;
}

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_RUNNER_INLINE_HPP_
