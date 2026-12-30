// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/core/include/tpp/firmware/core/runner.hpp runner.hpp: the runner owns the one wait of the program and calls the application. One task: it takes posted records, runs the alarms, pumps Link's
 * Connection and waits once. It also owns the life of the device (life.hpp): Boot puts every output at its safe level first, and Safe, a lost link and the
 * crash loop keep them there. It keeps no clock: run_due(now) takes the time and only run() reads it. Fixed arrays, no heap. @ingroup fw_core */
#ifndef TPP_FIRMWARE_RUNNER_HPP_
#define TPP_FIRMWARE_RUNNER_HPP_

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
#include "tpp/link.hpp"

namespace tpp::fw {

/// The runner: parts to start, a wiring table, alarms, posted records, the life of the device and the Connection to pump. Not copyable; one per program.
class Runner {
 public:
  static constexpr std::size_t kMaxParts = 8;     ///< Parts that can be added.
  static constexpr std::size_t kMaxWatches = 4;   ///< Buttons that can be watched.
  static constexpr std::uint32_t kPostSlots = 8;  ///< Records that can wait in the queue (a power of two).

  /// Makes the signal that run() sleeps on and the queue of posted records. @param options the times of the runner
  explicit Runner(const RunnerOptions& options = RunnerOptions{});
  /// Releases the signal. Not while run() is running.
  ~Runner();
  Runner(const Runner&) = delete;             ///< Not copyable.
  Runner& operator=(const Runner&) = delete;  ///< Not assignable.

  /// Says which part is on which pin and the safe level of each output; the table must outlive the runner. InvalidArgument for a table that WiringValid refuses. Before boot().
  /// The table is kept also when it is refused. When wire() or add() fails, an entry must still call boot() and then stop (no link, no start()): boot() puts every output
  /// of the table that the chip accepts at its safe level, so a mistake in the wiring leaves no output as it was. @param wiring the wiring table, which must outlive the runner @return Ok, or InvalidArgument for a table that WiringValid refuses
  link::Status wire(std::span<const Wire> wiring);
  /// Adds a part that start() will start; WouldBlock when kMaxParts are added already. @param part the part @return Ok, or WouldBlock when kMaxParts are added
  link::Status add(Part& part);
  /// Sets the Connection that run_due pumps and run() waits on, and takes its events (the session opened or was lost). BadState for a closed one. A session of the
  /// Connection before ends here, as lost. When the program closes the Connection itself, Link raises no event: the next round then treats the session as lost. @param conn the connection @return Ok, or BadState for a closed one
  link::Status attach(link::Connection conn);
  /// Sets what start() calls on leaving Check: the application's started(). @param hook what to call
  void on_start(Hook<std::uint64_t> hook) {
    start_ = hook;
  }
  /// Sets what is called when the session opens (the application's link_up()), with the time. @param hook what to call
  void on_link_up(Hook<std::uint64_t> hook) {
    up_ = hook;
  }
  /// Sets what is called when the session is lost (the application's link_lost()), with the time. @param hook what to call
  void on_link_lost(Hook<std::uint64_t> hook) {
    lost_ = hook;
  }
  /// Sets what is called for each posted record that is not the library's own. @param hook what to call
  void on_record(Hook<const Record&> hook) {
    record_ = hook;
  }
  /// Watches the button: its pin posts each change, and the debounced state is given to hook(pressed). WouldBlock when kMaxWatches are watched. Before start(). @param button the button @param hook gets the debounced state @return Ok, or WouldBlock when kMaxWatches are watched
  link::Status watch(Button& button, Hook<bool> hook);
  /// Turns the claim on: without an owner the device stays Unclaimed after Check, and holding the button of gate gives the owner up. Before start(); gate must outlive the runner. @param gate the claim
  void claim_by(ClaimGate& gate) {
    gate_ = &gate;
  }
  /// Says that records may be posted from outside the runner task, so that a wait on Link's own wait is bounded by latency_ms (watch() says it too). @param on true when records may be posted from outside the runner task
  void expect_posts(bool on) {
    posts_expected_ = on;
  }
  /// Sets the one service of the library that hears of its records, the link and each round (the standard device service); it must outlive the runner. @param listener the listener, which must outlive the runner
  void listen(RunnerListener& listener) {
    listener_ = &listener;
  }
  /// Asks for the PING also when no output needs the link: for a program that shows what a peer told it, and must hear (link_lost()) when that peer is gone without a word. @param on true to ask for the PING always
  void check_peer(bool on) {
    check_peer_ = on;
  }
  /// The times this runner was made with. @return the times this runner was made with
  const RunnerOptions& options() const {
    return opt_;
  }

  /// The first act of a device: the pins that commands drove before a crash (pin_memory.hpp) and every output of the wiring go to their safe level, each in one action and whatever happens to the others, then the reset reason and the crash count are read, and
  /// the state is Check, or Safe when the crash loop rule says so. A board calls it before anything else; start() calls it when it was not. The first failure of hw, or Ok. @param now the time now, in ms @return Ok, or the first error of a part
  link::Status boot(std::uint64_t now);
  /// Check: starts every part (not in Safe), arms the watches, and leaves Check for LinkWait, where the application's started() runs (not in Safe). The first failure of a part, or Ok. @param now the time now, in ms @return Ok, or the first error of a part
  link::Status start(std::uint64_t now);
  /// The life state now. @return the life state now
  Life life() const {
    return life_.state();
  }
  /// The life machine, for its history. @return the life machine, for its history
  const LifeMachine& machine() const {
    return life_;
  }
  /// True when commands may be served: the session is open and the device is Running. In Safe, and before the start, it is false. @return true when commands may be served
  bool serving() const {
    return life_.state() == Life::Running;
  }
  /// True when the claim is on and the device has no owner, in whatever state it is: then it answers only the claim, in Safe too. @return true when the claim is on and the device has no owner, in whatever state it is
  bool needs_owner() const {
    return gate_ != nullptr && !gate_->claimed();
  }
  /// What Boot learned: the reset reason and the crash count. @return what Boot learned
  const BootInfo& boot_info() const {
    return boot_info_;
  }
  /// Ends the program for a restart: the state is Boot and the chip restarts. In Safe one more try is allowed first (the count becomes kCrashLimit - 1). @param now the time now, in ms @return the error when the restart failed
  link::Status restart(std::uint64_t now);
  /// Feeds the watchdog; a handler that takes long calls it between its pieces.
  void feed();
  /// Asks to be called once at time when (the runner's milliseconds). WouldBlock when AlarmTable::kMax are set. @param when the time, in the runner's ms @param f what to call @return the id of the alarm, or WouldBlock
  template <class F> link::Result<AlarmId> once(std::uint64_t when, const F& f) {
    return alarms_.set(when, 0, f);
  }
  /// Asks to be called every period milliseconds, the first time period after now(). InvalidArgument for 0. @param period the period, in ms @param f what to call @return the id of the alarm, or the error
  template <class F> link::Result<AlarmId> every(std::uint64_t period, const F& f) {
    return period == 0 ? link::Result<AlarmId>(link::Status::InvalidArgument) : alarms_.set(now_ + period, period, f);
  }
  /// Cancels an alarm; NotFound when it is gone already (an alarm of kind once is gone after it ran). @param id the alarm @return Ok, or NotFound
  link::Status cancel(AlarmId id) {
    return alarms_.cancel(id);
  }
  /// The time of the last run_due or start; what every() counts from. @return the time of the last run_due or start
  std::uint64_t now() const {
    return now_;
  }

  /// Hands a record over from another task and wakes run(); WouldBlock when the queue is full (the record is dropped and counted). @param record the record @return Ok, or WouldBlock when the queue is full
  link::Status post(const Record& record) {
    return put(record, false);
  }
  /// The same from an interrupt: it wakes with the interrupt's call of the os layer. @param record the record @return Ok, or WouldBlock when the queue is full
  link::Status post_from_isr(const Record& record) {
    return put(record, true);
  }
  /// The function that a watched pin's interrupt calls (tpp_hw_post_fn); ctx is the runner. @param ctx the runner @param what what the record is @param value its value @return 0, or a negative Link code
  static int32_t post_c(void* ctx, std::uint32_t what, std::uint32_t value);
  /// How many records a full queue has dropped. @return how many records a full queue has dropped
  std::uint32_t dropped_posts() const {
    return dropped_.load(std::memory_order_relaxed);
  }

  /// One round at time now: takes the posted records, runs the due deadlines and alarms, pumps the Connection. Returns when to come back (UINT64_MAX: only something from outside). @param now the time now, in ms @return when to come back
  std::uint64_t run_due(std::uint64_t now);
  /// The only place that reads the clock and sleeps: run_due(tpp_os_now_ms()), then one wait until the time it gives, until stop(). Link's wait when the transport has one.
  void run();
  /// Ends run() from another task and wakes it.
  void stop();
  /// How many rounds run_due has done: a task that sleeps does not count. @return how many rounds run_due has done
  std::uint64_t rounds() const {
    return rounds_.load(std::memory_order_relaxed);
  }

 private:
  /// Puts a record in the queue and wakes the signal. @param record the record @param from_isr true in an interrupt @return Ok, WouldBlock when the queue is full, or BadState
  link::Status put(const Record& record, bool from_isr);
  /// Takes the records that wait and gives each to the watches or the application.
  void take_records();
  /// A record of the library: a change of a watched pin. @param record the record
  void library_record(const Record& record);
  /// The pin of watch i may have changed: starts its settling time again. @param i the watch
  void edge(std::size_t i);
  /// The settling time of watch i is over. @param i the watch
  void settled(std::size_t i);
  /// The Connection raised an event: Open or Lost move the life machine. @param event the event
  void link_event(const link::Event& event);
  /// Tells an event of the link to the life and then to the listener. @param event the event
  void tell(const link::Event& event);
  /// A session whose Connection the program closed is lost: Link itself says nothing then.
  void check_link();
  /// LinkWait or LinkLost ends: the session is open, the device is Running, and the application hears of it.
  void enter_running();
  /// Moves the life machine and notes the state in the retained block. @param to the new state
  void go(Life to);
  /// Puts the outputs of the wiring at their safe level: all of them, or those that need the link; by a new setup (Boot) or by a write. @param all all of them @param setup by a new setup @return the first error, or TPP_LINK_OK
  int32_t drive_safe(bool all, bool setup);
  /// True when an output that needs the link is not at its safe level. @return true when one is away
  bool away_from_safe() const;
  /// Ends Check, or Unclaimed: LinkWait and the application's started(), and Running when the session is open already; or Unclaimed when the claim is on and the device has no owner. @param now the time
  void enter_link_wait(std::uint64_t now);
  /// Leaves Unclaimed when a claim came, and gives the claim up when the button was held; when to come back. @param now the time @return when to come back
  std::uint64_t service_claim(std::uint64_t now);
  /// True when the application was started: not in Safe and not while Unclaimed. @return true when it runs
  bool app_runs() const {
    return life_.state() != Life::Safe && life_.state() != Life::Unclaimed;
  }
  /// Runs the deadlines of the life that are due: the healthy time, safe_after, the PING, the retry in Safe. @param now the time
  void service_deadlines(std::uint64_t now);
  /// While an output that needs the link is away from its safe level: with no link it goes safe after safe_after; with an open session a PING every safe_after / 2, so that a dead peer raises Lost. Returns the pump time after a PING left. @param now the time @return the pump time, or UINT64_MAX
  std::uint64_t service_ping(std::uint64_t now);
  /// The first of the deadlines of the life (UINT64_MAX: none). @return the deadline
  std::uint64_t next_deadline() const;

  RunnerOptions opt_;                 ///< The times.
  std::span<const Wire> wiring_;      ///< The wiring table.
  Part* parts_[kMaxParts]{};          ///< The parts to start.
  std::size_t nparts_ = 0;            ///< How many parts.
  ButtonWatch watches_[kMaxWatches];  ///< The watched buttons.
  std::size_t nwatches_ = 0;          ///< How many.
  AlarmTable alarms_;                 ///< The alarms.
  Holds holds_;                       ///< The hold times of the outputs (max_hold_ms): no alarm.
  LifeMachine life_;                  ///< The life of the device.
  CrashLoop crash_;                   ///< The crash loop rule over the retained block.
  BootInfo boot_info_;                ///< What Boot learned.
  link::Connection conn_;             ///< The link to pump.
  Hook<std::uint64_t> start_ /**< Called on leaving Check. */, up_ /**< Called when the session opens. */, lost_;  ///< Called when the session is lost.
  Hook<const Record&> record_;                                              ///< Called for each posted record of the application.
  ClaimGate* gate_ = nullptr;                                               ///< The claim, or null when it is off.
  bool session_ = false;                                                    ///< The session is open, in whatever state the device is.
  RunnerListener* listener_ = nullptr;                                      ///< The service of the library that listens, or null.
  tpp_link_handover queue_{};                                               ///< The queue of posted records: many producers, this task the consumer.
  alignas(8) unsigned char queue_mem_[kPostSlots * 32]{};                   ///< Its memory (32 bytes a slot is more than the queue needs).
  std::atomic<std::uint64_t> posted_{0};                                    ///< Records put.
  std::uint64_t taken_ = 0;                                                 ///< Records taken.
  std::atomic<std::uint32_t> dropped_{0};                                   ///< Records a full queue dropped.
  std::uint32_t drops_seen_ = 0;                                            ///< The drops after which the buttons were looked at.
  tpp_os_signal signal_{};                                                  ///< What run() sleeps on when the transport has no wait.
  bool signal_ok_ = false /**< The signal was made. */, queue_ok_ = false;  ///< The queue was made.
  std::atomic<bool> stop_{false};                                           ///< True asks run() to end.
  std::atomic<std::uint64_t> rounds_{0};                                    ///< Rounds done.
  std::uint64_t now_ = 0 /**< The time of the last round. */, gap_ = 0;     ///< The time between the last two rounds.
  std::uint64_t healthy_at_ = UINT64_MAX /**< When the crash count is cleared. */,
                safe_at_ = UINT64_MAX;  ///< When the outputs that need the link go safe after a lost link.
  std::uint64_t ping_at_ = UINT64_MAX /**< When the next PING is due (only while an output is away from safe). */,
                retry_at_ = UINT64_MAX;                                                    ///< When Safe tries one restart.
  bool booted_ = false /**< boot() ran. */, restarting_ = false;                           ///< restart() was called: nothing runs any more.
  bool posts_expected_ = false /**< Records may come from outside. */, wd_stuck_ = false;  ///< The watchdog cannot be stopped, so waits are cut short.
  bool ping_busy_ = false /**< A PING is in flight. */, check_peer_ = false;               ///< PING whenever a session is open.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_RUNNER_HPP_
