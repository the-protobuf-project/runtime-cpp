// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/run.cpp run.cpp: one command line from the words to the exit
 * code. @ingroup fw_ctl */
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <thread>

#include "feed.hpp"
#include "tpp/ctl/ctl.hpp"
#include "words.hpp"

namespace tpp::ctl {
namespace {
/// How long the handshake may take: a board that restarts when the port opens needs a few
/// seconds.
constexpr std::uint64_t kOpenWaitMs = 8000;

/// The name of a final status, as gRPC writes it. @param status the status @return its
/// name, or UNKNOWN
const char* StatusName(link::Rpc status) {
  constexpr const char* kNames[] = {"OK",
                                    "CANCELLED",
                                    "UNKNOWN",
                                    "INVALID_ARGUMENT",
                                    "DEADLINE_EXCEEDED",
                                    "NOT_FOUND",
                                    "ALREADY_EXISTS",
                                    "PERMISSION_DENIED",
                                    "RESOURCE_EXHAUSTED",
                                    "FAILED_PRECONDITION",
                                    "ABORTED",
                                    "OUT_OF_RANGE",
                                    "UNIMPLEMENTED",
                                    "INTERNAL",
                                    "UNAVAILABLE",
                                    "DATA_LOSS",
                                    "UNAUTHENTICATED"};
  const auto number = static_cast<std::size_t>(status);
  return number < std::size(kNames) ? kNames[number] : "UNKNOWN";
}

/// What the link said while it was not open, or since.
struct Seen {
  bool open = false;          ///< The session is open.
  bool lost = false;          ///< It was open and is gone.
  const char* why = nullptr;  ///< Why it will not open, or null.
};

/// Pumps the link until done() or for ms; what done() said. @param line the link
/// @param ms the longest time @param done says when to stop @return what done() says at
/// the end
template <class F>
bool PumpUntil(const link::Connection& line, std::uint64_t ms, const F& done) {
  for (const std::uint64_t start = Now(); !done() && Now() - start < ms;) {
    line.pump(Now());
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return done();
}
}  // namespace

int Run(int argc, char** argv, const Program& program, const Reach& reach) {
  const auto fail = [&program](const std::string& sentence) {
    std::fprintf(stderr, "%s: %s\n", program.name, sentence.c_str());
    return 1;
  };
  if (argc > 1 &&
      (std::strcmp(argv[1], "help") == 0 || std::strcmp(argv[1], "--help") == 0)) {
    const MethodRow* method = argc > 2 ? Find(program, argv[2]) : nullptr;
    if (method != nullptr) {
      PrintCommand(stdout, program, *method);
    } else {
      PrintUsage(stdout, program);
    }
    return argc > 2 && method == nullptr ? 2 : 0;
  }
  const Wish wish = ReadWish(argc, argv, program);
  if (!wish.wrong.empty()) {
    PrintUsage(stderr, program);
    fail(wish.wrong);
    return 2;
  }
  const bool streams =
      wish.method->kind == Kind::RequestStream || wish.method->kind == Kind::BothStreams;
  std::string error;
  Memory request = ReadFields(wish.method->request, wish.fields, error);
  if (!error.empty()) {
    fail(error + ". See: " + program.name + " help " + wish.method->command);
    return 2;
  }
  int os_error = 0;
  auto made = reach.open(wish.port, wish.key, os_error);
  if (!made) {
    return fail(
        "cannot open the port " + std::string(wish.port) + " (" +
        (os_error != 0 ? std::strerror(os_error) : "see the port's name and rights") +
        ")");
  }
  const link::Connection line = made.value();
  if (!reach.use(line)) {
    return fail("cannot use the service on the link");
  }
  Seen seen;
  (void)line->on_event([&seen, &wish](const link::Event& e) {
    if (e.code == link::Ev::Open) {
      seen.open = true;
    }
    if (e.code == link::Ev::Lost) {
      seen.lost = seen.open;
    }
    if (e.code == link::Ev::NamesDiffer || e.code == link::Ev::SchemasDiffer) {
      seen.why =
          "the device has another version of the proto: build this program and the "
          "firmware from the same one";
    }
    if (e.code == link::Ev::SecurityRefused) {
      seen.why = wish.key.given
                     ? "the device and this program do not have the same key and key "
                       "number: no session"
                     : "the device has encryption: give its key with --key-file PATH";
    }
    if (e.code == link::Ev::SecurityDiffers) {
      seen.why = "a key was given and the device has no encryption: no session";
    }
  });
  PumpUntil(line, kOpenWaitMs, [&seen] { return seen.open || seen.why != nullptr; });
  if (seen.why != nullptr) {
    return fail(seen.why);
  }
  if (!seen.open) {
    return fail(
        "nothing answered on the port: no Link handshake (is the device on, is this its "
        "Link port, and does it have encryption? Then it needs --key-file "
        "PATH)");
  }

  Flight flight(*wish.method, std::move(request), std::chrono::seconds(wish.timeout),
                [](const std::string& text) {
                  std::puts(text.c_str());
                  std::fflush(stdout);
                });
  flight.now = Now();
  if (!wish.method->start(reach.service(), flight)) {
    return fail("the call could not be sent (is a field too long?)");
  }
  Feed feed(wish);
  const bool watch = wish.stay >= 0 && (wish.method->kind == Kind::ReplyStream ||
                                        wish.method->kind == Kind::BothStreams);
  const std::uint64_t most = watch ? static_cast<std::uint64_t>(wish.stay) * 1000
                                   : UINT64_MAX;  // else Link's deadline ends the call
  PumpUntil(line, most, [&] {
    if (streams && error.empty()) {
      error = feed.Step(flight);
    }
    return flight.done || seen.lost || !error.empty();
  });
  const bool stopped = watch && !flight.done && !seen.lost && error.empty();
  if (stopped || !error.empty()) {
    flight.cancel();
    PumpUntil(line, 100, [] { return false; });  // the device hears of it
  }
  if (!error.empty()) {
    return fail(error);
  }
  if (!stopped && !flight.done) {
    return fail("the device is gone");
  }
  if (!stopped && flight.status != link::Rpc::Ok) {
    return fail(std::string("the call ended with ") + StatusName(flight.status));
  }
  if (!watch && wish.stay > 0 &&
      PumpUntil(line, static_cast<std::uint64_t>(wish.stay) * 1000,
                [&seen] { return seen.lost; })) {
    return fail("the device is gone");
  }
  link::Connection(line).close();
  return 0;
}

}  // namespace tpp::ctl
