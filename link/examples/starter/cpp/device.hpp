/** @file link/examples/starter/cpp/device.hpp The device of the starter in C++: the Thermometer service of acme.thermo.v1 as a program that has no idea what it runs on. It keeps a ring of the last 60 readings,
 * publishes one every interval, serves ConfigureReporting and serves ReplayReadings from the ring: the behaviour of ../device.c, through the generated service object
 * (Thermometer::Use) and its typed ports. It calls no platform function: the clock is the argument of Step, the temperature and what it says are the hooks of Device::Hooks,
 * and the link (UDP, Bluetooth, a wire in memory) is made by the caller and handed in as a Connection. @ingroup link_examples */
#ifndef STARTER_CPP_DEVICE_HPP_
#define STARTER_CPP_DEVICE_HPP_

#include <algorithm>
#include <cstdint>

#include "link.table.hpp"
#include "link/drivers/conn/conn.hpp"
#include "payload.hpp"

namespace starter {

namespace tl = acme::thermo::v1::link;  ///< The generated service Thermometer, its table and descriptors.
using namespace acme::thermo::v1;  // the messages of thermo.proto

inline constexpr std::uint32_t kRing = 60;  ///< How many readings the ring keeps, and the most that a replay may ask for (the bound of ReplayReadingsRequest.count).
inline constexpr std::uint64_t kMinIntervalMs = 100;  ///< The shortest interval, in ms (the lower bound of ConfigureReportingRequest.interval); a shorter one is refused with InvalidArgument, never raised to this.
inline constexpr std::uint64_t kMaxIntervalMs = 60000;  ///< The longest interval, in ms; a longer one is refused with InvalidArgument.
inline constexpr std::uint64_t kDefaultIntervalMs = 500;  ///< The interval at the start, in ms.
inline constexpr std::uint64_t kSlackMs = 20;  ///< How soon to come back while a publish waits for room (the replay does not wait on a timer: see Step::Ready in OnReplay).
inline constexpr std::uint32_t kUnit = 244;  ///< The packet and unit size of the link (244 is what a Bluetooth link carries).

/// The sizes of the link of the starter: the table's channels, message size and handlers, a stream window of 2, and two kept replies (a unary reply and the end of a stream can wait together: 44 bytes more).
inline constexpr tpp::link::Limits kLimits{.max_packet = kUnit, .mtu = kUnit, .channels = link_table::kChannelsNeeded, .max_message = link_table::kMaxMessage,
                                           .rx_slots = 2, .tx_slots = 2, .max_calls = 4, .handlers = link_table::kHandlersNeeded, .stream_window = 2, .parked = 2};
static_assert(link_table::Fits(kLimits) && tl::Thermometer::Fits(kLimits), "the limits hold the table and the service");

/// The Config of the link: the numbers of the table unit and the protobuf codec.
inline constexpr tpp::link::Config kConfig{.names = link_table::kNames, .schema_digest = link_table::kSchemaDigest, .codecs = {tpp::link::Codec::Protobuf}};

/// Something the device did, for the application to print or count.
struct Note {
  /// The kinds of Note; a and b are what each says.
  enum class Kind : std::uint8_t {
    Published = 1,     ///< A reading went out: a is its number (from 0), b its value.
    Configured,        ///< ConfigureReporting served: a is the interval asked for in ms, b the one in use (the same: the device never changes a value).
    ConfigureRefused,  ///< ConfigureReporting answered InvalidArgument: a is the interval asked for in ms.
    ReplayStarted,     ///< ReplayReadings accepted: a is the count asked for, b the number of readings that will be sent.
    ReplayRefused,     ///< ReplayReadings answered InvalidArgument: a is the count asked for.
    ReplayFinished,    ///< Every reading was sent and the call ended with Ok: a is the number of readings.
    ReplayEnded,       ///< The call ended without the device: a is the status (the number of tpp::link::Rpc).
  };
  Kind kind = Kind::Published;  ///< Which note.
  std::int64_t a = 0;           ///< What the kind says.
  std::int64_t b = 0;           ///< What the kind says.
};

/// The device: one for each Connection, which it serves and publishes on. Not copyable and not movable (the handlers keep its address); keep it where it is.
class Device {
 public:
  /// What the platform gives the device. temperature is required; note may be null.
  struct Hooks {
    void* user = nullptr;                              ///< Passed to both functions.
    std::int32_t (*temperature)(void* user) = nullptr;  ///< The temperature now, in hundredths of a degree Celsius (see ramp.hpp).
    void (*note)(void* user, const Note& n) = nullptr;  ///< What the device does, or null.
  };

  /// A device over conn; the service takes its entries on the link at once (see status). Call Start before the first Step.
  Device(const tpp::link::Connection& conn, const Hooks& hooks) : conn_(conn), hooks_(hooks), svc_(tl::Thermometer::Use(conn, tl::Thermometer::Codecs{})) {}
  /// Not copyable: the handlers point at this object.
  Device(const Device&) = delete;
  /// Not assignable.
  Device& operator=(const Device&) = delete;

  /// Serves ConfigureReporting and ReplayReadings; now is the clock at the start, the zero of the uptime of the readings. Ok, or why the service or a handler was refused.
  tpp::link::Status Start(std::uint64_t now) {
    if (!svc_.status() || hooks_.temperature == nullptr) return svc_.status() ? tpp::link::Status::InvalidArgument : svc_.status();
    started_ms_ = next_ms_ = now_ = now;
    const tpp::link::Status configure = svc_.ConfigureReporting().Serve(
        [this](const ConfigureReportingRequest& req, tpp::link::Reply<ConfigureReportingResponse> reply) { return OnConfigure(req, reply); });
    if (!configure) return configure;
    return svc_.ReplayReadings().Serve([this](tpp::link::Incoming<ReplayReadingsRequest>& in, tpp::link::StreamReply<ReplayReadingsResponse> out) {
      return OnReplay(in, out);
    });
  }

  /**
   * One turn of the loop at time now: the link receives (the handlers run, a replay among them), the reading that is due is taken and published, the link sends.
   * Returns when to come back, in the caller's milliseconds (give it to Connection::wait); UINT64_MAX once the connection is closed.
   */
  std::uint64_t Step(std::uint64_t now) {
    if (!conn_.open()) return UINT64_MAX;
    now_ = now;
    (void)conn_.pump(now);
    Sample(now);
    Publish(now);
    const std::uint64_t wake = std::min(conn_.pump(now), next_ms_);
    // A publish that found no room is tried again at the next turn: a topic has no credit and no Step::Ready, its room is a queue slot. A blocked replay is not: it waits for its Ready.
    return unsent_ ? std::min(wake, now + kSlackMs) : wake;
  }

  /// Ok, or why the service refused the link (a table of another link, no room in the handler table).
  tpp::link::Status status() const { return svc_.status(); }
  /// The readings taken so far.
  std::uint32_t total() const { return total_; }
  /// The interval in use, in milliseconds.
  std::uint64_t interval_ms() const { return interval_ms_; }

 private:
  /// A replay in progress: the right to answer, the readings copied when it started (so the ring may go on), the next one, the end.
  struct Replay {
    tpp::link::StreamReply<ReplayReadingsResponse> out{nullptr, 0};  ///< The right to answer the call.
    Reading items[kRing]{};                                           ///< The readings of the replay, oldest first.
    std::uint32_t at = 0, end = 0;                                    ///< The next reading to send and the end.
    bool active = false;                                              ///< True from the Start step to the end of the call.
  };

  /// Says a note to the hook.
  void Say(Note::Kind kind, std::int64_t a = 0, std::int64_t b = 0) const {
    if (hooks_.note != nullptr) hooks_.note(hooks_.user, Note{kind, a, b});
  }
  /// ConfigureReporting: an interval from 100 ms to 60 s, the limits included, is the one in use and is answered as asked, to the nanosecond. Any other, or none, is InvalidArgument
  /// with no response, and nothing changes: the interval in use stays (decided 2026-12-28). A reply that cannot be taken is Busy: sent again.
  tpp::link::Status OnConfigure(const ConfigureReportingRequest& req, tpp::link::Reply<ConfigureReportingResponse> reply) {
    const std::uint64_t asked = DurationMs(req.interval);
    if (!req.has_interval || !DurationWithin(req.interval, kMinIntervalMs, kMaxIntervalMs)) {
      if (!reply.fail(tpp::link::Rpc::InvalidArgument)) return tpp::link::Status::Busy;
      Say(Note::Kind::ConfigureRefused, static_cast<std::int64_t>(asked));
      return tpp::link::Status::Ok;
    }
    if (!reply.ok(ConfigureReportingResponse{.has_interval = true, .interval = req.interval})) return tpp::link::Status::Busy;
    interval_ms_ = asked;
    next_ms_ = now_ + asked;  // the new interval counts from the answer
    Say(Note::Kind::Configured, static_cast<std::int64_t>(asked), static_cast<std::int64_t>(asked));
    return tpp::link::Status::Ok;
  }
  /// ReplayReadings, all the steps: Start (count 1 to 60, one at a time, copied oldest first, sends what the credit allows), Ready (the credit is back: the rest; no timer), Failed and Ended.
  tpp::link::Status OnReplay(tpp::link::Incoming<ReplayReadingsRequest>& in, tpp::link::StreamReply<ReplayReadingsResponse> out) {
    using tpp::link::Step;
    if (in.step == Step::Failed) {  // a reply item or a grant failed for the host: the call ends with that status
      (void)out.fail(in.status == tpp::link::Rpc::Ok ? tpp::link::Rpc::Internal : in.status);
      replay_.active = false;
      Say(Note::Kind::ReplayEnded, static_cast<std::int64_t>(in.status));
    } else if (in.step == Step::Ended) {  // cancelled, deadline passed or session lost: free the state, or every later request is Busy
      replay_.active = false;
      Say(Note::Kind::ReplayEnded, static_cast<std::int64_t>(in.status));
    } else if (in.step == Step::Start) {
      const std::int32_t count = in.value->count;
      if (count < 1 || count > static_cast<std::int32_t>(kRing)) {  // the proto says 1 to 60
        if (!out.fail(tpp::link::Rpc::InvalidArgument)) return tpp::link::Status::Busy;
        Say(Note::Kind::ReplayRefused, count);
        return tpp::link::Status::Ok;
      }
      if (replay_.active) return tpp::link::Status::Busy;  // one at a time: the host sends the request again
      const std::uint32_t held = std::min(total_, kRing), n = std::min(static_cast<std::uint32_t>(count), held);
      for (std::uint32_t i = 0; i < n; ++i) replay_.items[i] = ring_[(total_ - n + i) % kRing];
      replay_.out = out;
      replay_.at = 0;
      replay_.end = n;
      replay_.active = true;
      Say(Note::Kind::ReplayStarted, count, n);
      ReplayPump();
    } else if (in.step == Step::Ready && replay_.active) ReplayPump();
    return tpp::link::Status::Ok;
  }
  /// Takes a reading when one is due: into the ring, and marked to be published when the session is open.
  void Sample(std::uint64_t now) {
    if (now < next_ms_) return;
    ring_[total_ % kRing] = Reading{.centi_celsius = hooks_.temperature(hooks_.user), .has_uptime = true, .uptime = DurationOf(now - started_ms_)};
    ++total_;
    next_ms_ = now + interval_ms_;
    unsent_ = conn_->state() == tpp::link::State::Open;
  }
  /// Publishes the newest reading; WouldBlock keeps it for the next turn, any other refusal drops it (a reading is not worth a queue).
  void Publish(std::uint64_t now) {
    if (!unsent_) return;
    const Reading& r = ring_[(total_ - 1) % kRing];
    const tpp::link::Status sent = svc_.PublishReading().Send(PublishReadingRequest{.has_reading = true, .reading = r}, now);
    if (sent == tpp::link::Status::WouldBlock) return;
    unsent_ = false;
    if (sent) Say(Note::Kind::Published, static_cast<std::int64_t>(total_) - 1, r.centi_celsius);
  }
  /// Sends the items of the replay until the host has no room (WouldBlock: Step::Ready goes on), then ends the call with Ok; a finish that finds no room is told by Step::Ready too. NotFound is the end of the call.
  void ReplayPump() {
    tpp::link::Status st;
    while (replay_.at < replay_.end && (st = replay_.out.send(ReplayReadingsResponse{.has_reading = true, .reading = replay_.items[replay_.at]}))) ++replay_.at;
    if (replay_.at == replay_.end) st = replay_.out.finish();
    if (st) Say(Note::Kind::ReplayFinished, replay_.end);
    if (st == tpp::link::Status::WouldBlock || st == tpp::link::Status::Busy) return;
    if (!st && st != tpp::link::Status::NotFound) (void)replay_.out.fail(tpp::link::Rpc::Internal);
    replay_.active = false;
  }

  tpp::link::Connection conn_;  ///< The link of the device.
  Hooks hooks_;                 ///< The platform's functions.
  tl::Thermometer svc_;         ///< The generated service object: its ports are the members that the device serves and publishes.
  Reading ring_[kRing]{};       ///< The reading number n is ring_[n % kRing].
  Replay replay_;               ///< The replay in progress.
  std::uint32_t total_ = 0;     ///< Readings taken so far.
  std::uint64_t interval_ms_ = kDefaultIntervalMs, started_ms_ = 0, next_ms_ = 0, now_ = 0;  ///< The interval in use, the clock at Start, when the next reading is due, the clock of this turn.
  bool unsent_ = false;         ///< The newest reading was not published yet.
};

}  // namespace starter

#endif  // STARTER_CPP_DEVICE_HPP_
