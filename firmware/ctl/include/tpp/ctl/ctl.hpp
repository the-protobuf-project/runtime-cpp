// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/include/tpp/ctl/ctl.hpp ctl.hpp: the command-line client of a
 * service: PROGRAM PORT COMMAND --field value. A generated file has the table of the
 * service and a main() that calls Main. This is a program for a computer: it uses the
 * heap and never runs on a device. The link is plain without a key, and never plain with
 * one. @ingroup fw_ctl */
#ifndef TPP_CTL_CTL_HPP_
#define TPP_CTL_CTL_HPP_

#include <functional>
#include <optional>

#include "tpp/ctl/flight.hpp"
#include "tpp/ctl/key.hpp"

namespace tpp::ctl {

/// How the program reaches the device.
struct Reach {
  /// Opens the port, with the protection of the key when one is given; os_error gets
  /// errno when the system refused.
  std::function<link::Result<link::Connection>(const char* port, const Key& key,
                                               int& os_error)>
      open;
  /// Takes the service on the link.
  std::function<link::Status(const link::Connection&)> use;
  /// The service, for MethodRow::start.
  std::function<const void*()> service;
};

/// Runs one command line. Returns the exit code: 0 when the call succeeded, 1 with one
/// sentence on stderr when it did not, 2 for a wrong command line. @param argc the count
/// of argv @param argv the command line @param program the program of the service
/// @param reach how to reach the device @return the exit code: 0, 1 or 2
int Run(int argc, char** argv, const Program& program, const Reach& reach);

/// Runs one command line over a serial port, for the service that Link generated for the
/// host. @param argc the count of argv @param argv the command line @param program the
/// program of the service @param config the configuration of the link @return the exit
/// code
template <class Service, link::Limits kLimits>
int Main(int argc, char** argv, const Program& program, const link::Config& config) {
  std::optional<Service> service;
  Reach reach;
  reach.open = [&config](const char* port, const Key& key, int& os_error) {
    return Open<kLimits>(port, config, key, os_error);
  };
  reach.use = [&service](const link::Connection& line) {
    service.emplace(Service::Use(line, typename Service::Codecs{}));
    return service->status();
  };
  reach.service = [&service]() -> const void* { return &*service; };
  return Run(argc, argv, program, reach);
}

}  // namespace tpp::ctl

#endif  // TPP_CTL_CTL_HPP_
