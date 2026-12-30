// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/bluetooth/test/fake.h A fake Bluetooth stack for the tests: a port (the functions of port.h) that a test drives as a central would, and that posts its records from
 * a task of its own, as a real stack does. One stack per program (a port is a singleton); Reset() between tests. @ingroup link_bluetooth */
#ifndef TPP_LINK_BLUETOOTH_TEST_FAKE_H_
#define TPP_LINK_BLUETOOTH_TEST_FAKE_H_

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "link/drivers/bluetooth/port.h"

namespace btfake {

/// A byte string.
using Bytes = std::vector<std::uint8_t>;

/// The stack and its task. The "central" methods queue work for the task, which posts the records; the "port" methods are what the binding calls.
class Stack {
 public:
  /// The one stack of the process; its task starts at the first call.
  static Stack& Get();
  void Reset();                                                            ///< ends the task, forgets everything: the next connection is generation 0 again
  void Connect();                                                          ///< a central connects: CONNECTED, with the next generation
  void Mtu(int mtu);                                                       ///< the ATT MTU is now mtu
  void Subscribe(bool on);                                                 ///< the CCCD write; with encryption required it is reported only after Pair()
  void Pair();                                                             ///< the link is encrypted now
  void Write(const Bytes& unit);                                           ///< one write to "to device"
  void Drop(int reason = 8);                                               ///< the connection ends: DISCONNECTED
  void Raw(int kind, int generation, int value, const Bytes& bytes = {});  ///< exactly this record, from the task
  void Flush();                                                            ///< returns when the task has done what was queued before
  void Complete(std::int32_t value);                                       ///< hold mode: report the open notification now
  bool Heard(Bytes* unit);  ///< the oldest notification that the stack took and the central has not read; false if none
  /// Calls done every millisecond until it is true or ms have passed; true when it is.
  bool WaitFor(const std::function<bool()>& done, int ms = 3000);

  /// What a test sets before it acts.
  void NotifyOutcomes(std::vector<std::int32_t> v);  // the reports of the next notifications, in order (default 0: taken); then 0 again
  /// the report comes ms later, from the task (default 0)
  void Delay(int ms) {
    delay_ms_ = ms;
  }
  /// the report is posted inside the call of notify
  void Inline(bool on) {
    inline_ = on;
  }
  /// no report at all until Complete()
  void Hold(bool on) {
    hold_ = on;
  }
  /// notify itself answers rc
  void FailNotify(std::int32_t rc) {
    fail_rc_ = rc;
  }
  /// The next register of the port fails with the code 77.
  void FailRegister(bool on) {
    fail_register_ = on;
  }
  /// The next start of the port fails with the code 77.
  void FailStart(bool on) {
    fail_start_ = on;
  }
  /// disconnect() answers OK and no DISCONNECTED follows
  void QuietDisconnect(bool on) {
    quiet_ = on;
  }

  /// What the binding did (read after Flush or WaitFor).
  std::atomic<int> registers{0}, binds{0}, unbinds{0}, starts{0}, stops{0}, notifies{0}, disconnects{0}, violations{0}, refused_posts{0};
  /// The flag that the table was registered with.
  std::atomic<std::uint32_t> encrypted{0};
  std::atomic<std::int32_t> error{0};  ///< what tpp_bt_port_error answers: 77 after a refused register or start
  /// The state of the stack as the binding sees it.
  std::atomic<bool> registered{false}, running{false};
  std::atomic<bool> connected{false}, subscribed{false};  ///< the central's state at the stack, for a second Link that mirrors the central
  /// the ATT MTU, the number of connections, adds to the attribute table, the latest answer of post
  std::atomic<int> att{23}, epoch{0}, table_changes{0}, post_rc{0};
  std::atomic<std::uint32_t> preferred_unit{0};  ///< what the port asked of the binding (tpp_bt_sink_max_unit) at bind
  std::vector<std::string> log;                  ///< "notify", "stop", "unbind", "disconnect" in the order of the calls
  /// The name that the stack advertises.
  std::string name;
  std::vector<Bytes> offered;  ///< every unit that notify was called with (a test reads it after Flush)

  /// The port functions.
  std::int32_t PortRegister(std::uint32_t encrypted);
  /// Binds the sink of the binding.
  std::int32_t PortBind(tpp_bt_sink* sink);
  /// Starts advertising under name.
  std::int32_t PortStart(const char* name);
  /// Stops the stack.
  void PortStop();
  /// Opens a notification.
  std::int32_t PortNotify(const std::uint8_t* unit, std::uint32_t len);
  /// Disconnects the central.
  std::int32_t PortDisconnect();

 private:
  /// The clock of the task.
  using Clock = std::chrono::steady_clock;
  /// Queues a job for the task, delay_ms from now.
  void Run(std::function<void()> job, int delay_ms = 0);
  void PostLocked(int kind, int generation, int value, const Bytes& bytes);  ///< the callbacks of a stack: m_ held
  /// The task: runs the jobs when they are due.
  void Loop();
  void Finish(std::int32_t value, const Bytes& unit, int generation);  ///< the report of a notification (m_ held)
  /// Ends the connection of the central (m_ held).
  void DropLocked(int reason);

  /// Guards the state below.
  std::mutex m_;
  /// Wakes the task.
  std::condition_variable cv_;
  /// The jobs by due time.
  std::map<std::pair<Clock::time_point, std::uint64_t>, std::function<void()>> jobs_;
  /// The task.
  std::thread task_;
  /// What the central has done: connected, subscribed, encrypted, a notification open, a subscription held until the pairing.
  bool stop_ = false, connected_ = false, subscribed_ = false, paired_ = false, open_ = false, held_sub_ = false;
  /// The knobs of a test.
  bool inline_ = false, hold_ = false, quiet_ = false, fail_register_ = false, fail_start_ = false;
  /// The delay of a report and the ATT MTU.
  int delay_ms_ = 0, att_ = 23;
  /// The answer of notify.
  std::int32_t fail_rc_ = 0;
  /// Counters of the jobs.
  std::uint64_t seq_ = 0, done_ = 0;
  /// The generation of the connection.
  std::uint8_t generation_ = 0;
  /// The sink of the binding.
  tpp_bt_sink* sink_ = nullptr;
  /// The reports of the next notifications.
  std::deque<std::int32_t> outcomes_;
  /// The notifications that the central has not read.
  std::deque<Bytes> heard_;
  /// The unit of the open notification.
  Bytes open_unit_;
};

}  // namespace btfake

#endif  // TPP_LINK_BLUETOOTH_TEST_FAKE_H_
