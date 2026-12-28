// The app of the thermometer for a board: a program of the computer that opens a serial port or a UDP socket, reads the temperatures, and checks what the
// device answers: interval 250 is taken, interval 0 is refused, then 200 calls one after the other are timed. It prints one line for each check.
//   thermometer_app serial /dev/cu.usbmodem2101 [SECONDS]
//   thermometer_app udp DEVICE_ADDRESS:4000 [SECONDS]        (binds port 4001, the default peer of the board's program)
// Exit status 0: the session opened, every check passed and no reading was missing.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "link/drivers/serial/serial.hpp"
#include "link/drivers/udp/udp.hpp"
#include "link/examples/thermometer/contract.hpp"
#include "link/platforms/os/os.h"

namespace {

using namespace tpp::link;
using namespace thermometer;

constinit Storage<kLineLimits> g_app;  // either transport

constexpr std::uint32_t kTimedCalls = 200;

// The app: the readings as they come, and the calls one after the other.
class App {
 public:
  explicit App(Connection c) : c_(std::move(c)) {}

  Status Start() {
    began_ = tpp_os_now_ms();
    return c_->on(kReading, [this](const Reading& r) {
      const std::int32_t step = r.centi_c - last_;
      if (readings_ != 0 && step != 1 && step != -99) ++gaps_;  // the device counts 21.50 to 22.49 and starts again
      last_ = r.centi_c;
      if (readings_++ == 0) std::printf("reading 1: %.2f C\n", r.centi_c / 100.0);
    });
  }

  // One round; false when the link refused a call.
  bool Step(std::uint64_t now) {
    next_ = c_.pump(now);
    const bool open = c_->state() == State::Open;
    if (open != open_) {
      open_ = open;
      if (open) ++sessions_;
      std::printf("%s after %llu ms\n", open ? "open" : "not open", static_cast<unsigned long long>(now - began_));
    }
    if (!open || busy_ || calls_ >= kTimedCalls + 3) return true;
    const std::uint32_t want = calls_ == 0 ? 250U : calls_ == 1 ? 0U : calls_ == kTimedCalls + 2 ? 1000U : 250U;
    asked_ = now;
    auto started = c_->call(kSetInterval, Interval{want}, 2000, [this, want](const Outcome<Interval>& o) { Ended(want, o); }, now);
    if (!started) return started.status() == Status::Busy;
    busy_ = true;
    call_ = std::move(started.value());
    next_ = c_.pump(now);  // send it now: the time from before the call would let the wait sleep over it
    return true;
  }

  void Wait(std::uint64_t until) { c_.wait(std::min(next_, until)); }

  // The summary; true when all is as it should be.
  bool Report(std::uint64_t now) const {
    std::printf("calls: %u answered, %u wrong, round trip average %.1f ms, longest %llu ms\n", calls_, wrong_,
                timed_ == 0 ? 0.0 : static_cast<double>(total_ms_) / timed_, static_cast<unsigned long long>(longest_ms_));
    std::printf("readings: %u in %.1f s, %u gaps; sessions: %u\n", readings_, static_cast<double>(now - began_) / 1000.0, gaps_, sessions_);
    return calls_ == kTimedCalls + 3 && wrong_ == 0 && readings_ > 0 && gaps_ == 0 && sessions_ == 1;
  }

 private:
  void Ended(std::uint32_t want, const Outcome<Interval>& o) {
    const std::uint64_t took = tpp_os_now_ms() - asked_;
    const bool right = want == 0 ? o.status == Rpc::InvalidArgument : o.ok() && o.value.ms == want;
    if (!right) ++wrong_;
    if (calls_ < 2 || !right) std::printf("interval %u: status %d, %s\n", want, static_cast<int>(o.status), right ? "as expected" : "WRONG");
    ++calls_;
    ++timed_;
    total_ms_ += took;
    longest_ms_ = std::max(longest_ms_, took);
    busy_ = false;
  }

  Connection c_;
  Call call_;
  std::uint64_t began_ = 0, next_ = 0, asked_ = 0, total_ms_ = 0, longest_ms_ = 0;
  std::uint32_t readings_ = 0, gaps_ = 0, sessions_ = 0, calls_ = 0, wrong_ = 0, timed_ = 0;
  std::int32_t last_ = 0;
  bool open_ = false, busy_ = false;
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3 || (std::strcmp(argv[1], "serial") != 0 && std::strcmp(argv[1], "udp") != 0)) {
    std::puts("usage: thermometer_app serial PATH [SECONDS] | udp ADDRESS:PORT [SECONDS]");
    return 2;
  }
  const std::uint64_t seconds = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : 20;
  int os_error = 0;
  auto made = std::strcmp(argv[1], "serial") == 0 ? serial::Connect(g_app, argv[2], kConfig, serial::Options{.os_error = &os_error})
                                                  : udp::Connect(g_app, argv[2], kConfig, udp::Options{.bind_port = 4001});
  if (!made) {
    std::printf("connect failed: %d (errno %d)\n", static_cast<int>(made.status().value()), os_error);
    return 1;
  }
  App app(std::move(made.value()));
  if (!app.Start()) return 1;
  const std::uint64_t end = tpp_os_now_ms() + seconds * 1000;
  for (std::uint64_t now = tpp_os_now_ms(); now < end; now = tpp_os_now_ms()) {
    if (!app.Step(now)) return 1;
    app.Wait(end);
  }
  return app.Report(tpp_os_now_ms()) ? 0 : 1;
}
