// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/report.hpp What the starter's programs say, as the
 * lines of the transcript that the tests read ("device: ..."), the same lines as
 * ../report.c: the hook of the device's notes and the application's own event hook. They
 * print with printf, so they are for a computer and for a board with a console; the
 * device itself prints nothing. @ingroup link_examples */
#ifndef STARTER_CPP_REPORT_HPP_
#define STARTER_CPP_REPORT_HPP_

#include <cinttypes>
#include <cstdint>
#include <cstdio>

#include "device.hpp"

namespace starter {

/// Prints a note (the hook Device::Hooks::note); user is not used.
inline void ReportNote(void*, const Note& n) {
  static constexpr char kService[] = "acme.thermo.v1.Thermometer";
  const auto a = static_cast<long long>(n.a), b = static_cast<long long>(n.b);
  switch (n.kind) {
    case Note::Kind::Published:  // the first five readings and then every tenth: the
                                 // transcript stays short at 100 ms
      if (n.a >= 5 && n.a % 10 != 0) {
        break;
      }
      std::printf("device: %s.PublishReading: reading %lld is %lld centi-celsius\n",
                  kService, a, b);
      break;
    case Note::Kind::Configured:
      std::printf("device: interval %lld ms\n", b);
      break;
    case Note::Kind::ConfigureRefused:
      std::printf("device: refused ConfigureReporting\n");
      break;
    case Note::Kind::ReplayStarted:
      std::printf("device: %s.ReplayReadings served: %lld asked, %lld in the ring\n",
                  kService, a, b);
      break;
    case Note::Kind::ReplayRefused:
      std::printf("device: refused ReplayReadings\n");
      break;
    case Note::Kind::ReplayFinished:
      std::printf("device: %s.ReplayReadings finished: %lld readings sent\n", kService,
                  a);
      break;
    case Note::Kind::ReplayEnded:
      std::printf("device: %s.ReplayReadings ended: status %lld (%s)\n", kService, a,
                  n.a == static_cast<int>(tpp::link::Rpc::Cancelled) ? "cancelled"
                  : n.a == static_cast<int>(tpp::link::Rpc::DeadlineExceeded)
                      ? "deadline exceeded"
                  : n.a == static_cast<int>(tpp::link::Rpc::Unavailable) ? "session lost"
                                                                         : "other");
      break;
  }
}

/// Installs the event hook of the application on c: prints the session events (open with
/// the names both sides agree on, lost) and the calls that ended. Ok, or why it was
/// refused.
inline tpp::link::Status WatchEvents(const tpp::link::Connection& c) {
  return c->on_event([c](const tpp::link::Event& e) {
    using tpp::link::Ev;
    tpp_link_peer_info info{};
    if (e.code == Ev::Open && c->peer_info(info)) {
      std::printf("device: session open: names agreed %" PRIu32 ", schemas equal %s\n",
                  info.agreed_names, info.schemas_equal != 0u ? "true" : "false");
    } else if (e.code == Ev::Lost) {
      std::printf("device: session closed (lost)\n");
    } else if (e.code == Ev::CallCancelled) {
      std::printf("device: call %d cancelled by the host\n", static_cast<int>(e.arg));
    } else if (e.code == Ev::CallExpired) {
      std::printf("device: call %d expired (deadline passed)\n", static_cast<int>(e.arg));
    }
  });
}

}  // namespace starter

#endif  // STARTER_CPP_REPORT_HPP_
