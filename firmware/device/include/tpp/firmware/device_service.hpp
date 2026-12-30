// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/device/include/tpp/firmware/device_service.hpp device_service.hpp: the standard service of a device, tpp.firmware.v1.Device: it answers ExecuteCommand and publishes events. A generated application base owns one when
 * firmware.yaml says "device_service: true". Everything runs on the runner's task; no heap. It is compiled in a project (see device_codec.hpp). @ingroup fw_device */
#ifndef TPP_FIRMWARE_DEVICE_SERVICE_HPP_
#define TPP_FIRMWARE_DEVICE_SERVICE_HPP_

#include <cstdint>
#include <optional>
#include <span>

#include "tpp/firmware/claim/claim_serve.hpp"
#include "tpp/firmware/health/counts.hpp"
#include "tpp/firmware/device_codec.hpp"
#include "tpp/firmware/health/kept_log.hpp"
#include "tpp/firmware/health/log_ring.hpp"
#include "tpp/firmware/pins/pin_desk.hpp"
#include "tpp/firmware/parts/probe.hpp"
#include "tpp/firmware/core/runner.hpp"
#include "tpp/firmware/settings/settings_gate.hpp"

namespace tpp::fw {

/// How a peer reaches the device over one Connection. Over a radio only reading is allowed, unless the project says dev_open_radio.
enum class Reach : std::uint8_t {
  Cable,  ///< A cable, or memory in a test.
  Radio,  ///< UDP or Bluetooth: anyone in range.
};

/// What the generator knows of the device: what describe answers, and what the pin commands may do.
struct DeviceInfo {
  const char* board = "";            ///< The board, at most 24 bytes.
  const char* chip = "";             ///< The chip, at most 16 bytes.
  const char* framework = "";        ///< The framework of the build, at most 16 bytes.
  const char* build = "";            ///< The board with the framework, at most 24 bytes.
  const char* version = "";          ///< The version of the firmware, at most 16 bytes.
  BoardPins pins;                    ///< The pin table of the board.
  std::span<const Wire> wiring;      ///< The wiring of the project.
  std::span<const PartProbe> parts;  ///< The parts to watch for faults, at most 32.
  bool pins_open = false;            ///< "pins: open": commands may use the free pins.
  bool open_radio = false;           ///< "dev_open_radio: true": the radio rule is off.
};

/// The standard service. One per program; it must outlive the runner's use of it.
class DeviceService final : private RunnerListener {
 public:
  using Request = firmware::v1::ExecuteCommandRequest;    ///< One command.
  using Response = firmware::v1::ExecuteCommandResponse;  ///< Its result.
  using Event = firmware::v1::PublishEventRequest;        ///< One event.
  static constexpr std::uint32_t kRestartGraceMs = 100;   ///< The shortest time between the answer to restart and the restart, so that the answer leaves.
  static constexpr std::int32_t kDefaultPwmHz = 1000;     ///< The frequency of a PWM output when pin_setup says 0: the default of a dimmer.
  static constexpr std::uint32_t kStoreQuietMs = 60'000;  ///< The time between two reports of a store that fails.
  /// What this board and this program can do of the commands that not every device has.
  struct Able {
    bool adc;       ///< A pin can read a voltage.
    bool pwm;       ///< A pin can carry a PWM.
    bool settings;  ///< The program has settings.
  };

  /// A service of the device that info describes; what info points to must outlive it. @param info the facts of the device, which must outlive the service
  explicit DeviceService(const DeviceInfo& info);
  DeviceService(const DeviceService&) = delete;             ///< Not copyable: the runner and Link hold its address.
  DeviceService& operator=(const DeviceService&) = delete;  ///< Not assignable.
  /// Serves ExecuteCommand over conn and listens to runner. After Runner::boot or before it, and before Runner::start. Ok, or why Link refused the service. @param conn the connection @param runner the runner @param reach how the device is reached @return Ok, or why Link refused the service
  link::Status bind(link::Connection conn, Runner& runner, Reach reach);
  /// Answers the command claim with claim; while the device has no owner, in Safe too, every other command gets FAILED_PRECONDITION
  /// (when a newer firmware wrote the owner, describe, supported, health and log_read are answered too). Without it claim is "not supported here".
  /// Before Runner::start; claim must outlive the service. The runner needs Runner::claim_by as well. @param claim the claim, which must outlive the service
  void claim_by(Claim& claim) {
    claim_ = &claim;
    take_claim_ = &AnswerClaim;  // named only here, so that a device with no claim links neither the claim nor the store
  }
  /// Answers the setting commands with settings, which must outlive the service. Without it they are "not supported here". Before Runner::start. @param settings the settings, which must outlive the service
  void settings_by(SettingsGate& settings) { settings_ = &settings; }
  /// How many commands the radio rule has refused since the start. @return how many commands the radio rule has refused since the start
  std::uint32_t refusals() const { return refusals_; }

  LogRing log;  ///< The log of the device. The application may write to it too, on the runner's task.

 private:
  /// A watched pin changed: sends the event, or keeps it. @param record the change: the pin and its level
  void record(const Record& record) override;
  /// The session opened or was lost. @param event what happened
  void link_event(const link::Event& event) override;
  /// Does what is due: a restart, the end of holds, the safe levels, the events. @param now the time
  void round(std::uint64_t now) override;
  /// When something is due next. @return the time, or now when something is due at once
  std::uint64_t next() const override;
  /// The device restarts: the pins that commands drove go safe.
  void stopping() override { desk_.make_safe(); }

  /// Answers one call: the radio rule, the command, the reply. @param in the command @param reply where the answer goes
  /// @return Ok, or Busy when Link had no room for the answer
  link::Status execute(const Request& in, const link::Reply<Response>& reply);
  /// Runs one command and fills out, which is zero. @param in the command @param out the answer
  void answer(const Request& in, Response& out);
  /// Runs a command that a batch may hold too. False when tag is none of them.
  template <class In, class Out>
  bool step(std::uint32_t tag, const In& in, Out& out);
  /// Ok when the device is in a state that serves pin commands. @return Ok, or Unimplemented in safe mode
  Ending ready() const;

  /// claim. Not over a batch. @return Ok, or why not
  Ending take_claim();
  Ending setup(const tpp_firmware_v1_PinSetupCommand& in);                                           ///< pin_setup. @param in the command @return Ok, or why not
  Ending write(const tpp_firmware_v1_PinWriteCommand& in);                                           ///< pin_write. @param in the command @return Ok, or why not
  Ending read(const tpp_firmware_v1_PinReadCommand& in, tpp_firmware_v1_PinReadReply& out) const;    ///< pin_read. @param in the command @param out the level @return Ok, or why not
  Ending watch(const tpp_firmware_v1_PinWatchCommand& in);                                           ///< pin_watch. @param in the command @return Ok, or why not
  Ending analog(const tpp_firmware_v1_AnalogReadCommand& in, tpp_firmware_v1_AnalogReadReply& out) const;  ///< analog_read. @param in the command @param out the voltage @return Ok, or why not
  Ending pwm(const tpp_firmware_v1_PwmWriteCommand& in);                                             ///< pwm_write. @param in the command @return Ok, or why not
  Ending list(const tpp_firmware_v1_SettingListCommand& in, tpp_firmware_v1_SettingListReply& out);  ///< setting_list. @param in the command @param out one page of settings @return Ok, or why not
  Ending setting(const tpp_firmware_v1_SettingReadCommand& in, tpp_firmware_v1_SettingReadReply& out);  ///< setting_read. @param in the command @param out the value @return Ok, or why not
  Ending keep(const tpp_firmware_v1_SettingWriteCommand& in);                                        ///< setting_write. @param in the command @return Ok, or why not
  Ending defaults();                                                                                 ///< settings_reset. @return Ok, or why not
  Able able() const;                                                                                 ///< What the board and the program can do. @return what they can do
  Ending level(const tpp_firmware_v1_LogLevelCommand& in);                                           ///< log_level. @param in the command @return Ok, or why not
  Ending restart(const tpp_firmware_v1_RestartCommand& in);                                          ///< restart: notes the time; the round does it. @param in the command @return Ok, or why not
  void describe(tpp_firmware_v1_DescribeReply& out) const;                                           ///< describe. @param out the answer
  void health(tpp_firmware_v1_HealthReply& out) const;                                               ///< health. @param out the answer
  Ending lines(const tpp_firmware_v1_LogReadCommand& in, tpp_firmware_v1_LogReadReply& out) const;   ///< log_read. @param in the command @param out the lines @return Ok, or why not
  Ending batch(const tpp_firmware_v1_BatchCommand& in, tpp_firmware_v1_BatchReply& out);             ///< batch. @param in the steps @param out their results @return Ok, or why not

  /// Counts this start in the fault counters, once, when Boot has read the reset reason; puts the kept lines of the starts before into the log, and keeps new ones from then on.
  void count_start();
  /// The first round after the start: writes the first line of the log. @param now the time
  void begin(std::uint64_t now);
  /// Keeps the pins that commands drove safe: ends holds, and after a lost link puts all of them at their safe levels. @param now the time
  void guard(std::uint64_t now);
  /// Sends the events that wait, until Link has no room. @param now the time
  void publish(std::uint64_t now);
  /// Sends one event. False when it must be tried again. @param event the event @param now the time @return true when it was sent
  bool send(const Event& event, std::uint64_t now);
  /// Sends the settings that changed. False when it must be tried again. @param now the time @return true when all were sent
  bool publish_settings(std::uint64_t now);
  /// How many times the store failed since the start; 0 when the program has none. @return the count
  std::uint32_t store_failures() const;
  /// Notes new failures of the store, for the log and the event: the first at once, later ones together, at most once each kStoreQuietMs. @param now the time
  void look_at_store(std::uint64_t now);
  /// Sends the change of a watched pin to level. @param pin the pin @param high its level @param now the time @return true when it was sent
  bool send_pin(std::uint32_t pin, bool high, std::uint64_t now);
  /// A watched pin has this level now: sends the event, or keeps it. @param pin the pin @param high its level
  void take_level(std::uint32_t pin, bool high);
  /// Reads each watched pin and tells the ones that differ from the last level that is known: a full queue may have dropped the change.
  void look_at_pins();
  /// One bit for each part that is faulty now. @return the bits
  std::uint32_t faulty() const;

  DeviceInfo info_;                                         ///< What the generator knows.
  Runner* runner_ = nullptr;                                ///< The runner, after bind.
  link::Connection conn_;                                   ///< The link, for the PING.
  std::optional<firmware::v1::link::Device> service_;       ///< The service on the link.
  Claim* claim_ = nullptr;                                  ///< The claim, or null when it is off.
  ClaimAnswer (*take_claim_)(Claim&) = nullptr;             ///< AnswerClaim, when the claim is on.
  SettingsGate* settings_ = nullptr;                        ///< The settings, or null when the program has none.
  Reach reach_ = Reach::Radio;                              ///< How the peer reaches us.
  PinDesk desk_;                                            ///< The pins that commands set up.
  CountBook counts_;                                        ///< The fault counters.
  KeptLog kept_;                                            ///< The Error and Warn lines that survive a restart.
  std::uint64_t began_at_ = 0;                              ///< The time of the first round.
  std::uint64_t restart_at_ = UINT64_MAX;                   ///< When a restart that was asked for is due.
  std::uint64_t asked_at_ = UINT64_MAX;                     ///< The same while the answer is not yet taken by Link.
  std::uint64_t safe_at_ = UINT64_MAX;                      ///< When the pins go safe after a lost link.
  std::uint64_t ping_at_ = UINT64_MAX;                      ///< When the next PING is due (only while a commanded pin is away from its safe level).
  std::uint64_t retry_at_ = UINT64_MAX;                     ///< When an event that found no room is tried again.
  std::uint64_t pins_waiting_ = 0;                          ///< The watched pins whose last change was not sent.
  std::uint64_t pins_high_ = 0;                             ///< The last known level of each watched pin.
  std::uint32_t parts_told_ = 0;                            ///< The faulty parts that were seen.
  std::uint32_t parts_waiting_ = 0;                         ///< Those whose event was not sent.
  std::uint32_t drops_told_ = 0;                            ///< The dropped posts that were seen.
  std::uint32_t store_told_ = 0;                            ///< The failures of the store that were seen.
  std::uint64_t store_quiet_ = 0;                           ///< Until when failures of the store are only counted.
  bool store_waiting_ = false;                              ///< The event "store" was not sent yet.
  bool look_again_ = false;                                 ///< Posts were dropped in the last round: look at the watched pins once more.
  std::uint32_t refusals_ = 0;                              ///< Commands the radio rule refused.
  bool locked_told_ = false;                                ///< The log says that a newer firmware wrote the owner.
  bool counted_ = false;                                    ///< This start is counted.
  bool began_ = false;                                      ///< The first round ran.
  bool open_ = false;                                       ///< The session is open.
  bool started_waiting_ = true;                             ///< The event "started" was not sent yet.
  bool overload_waiting_ = false;                           ///< The event "overload" was not sent yet.
  bool ping_busy_ = false;                                  ///< A PING is in flight.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_DEVICE_SERVICE_HPP_
