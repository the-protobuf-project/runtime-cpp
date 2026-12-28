// ctl.hpp: the command-line client of a service: PROGRAM PORT COMMAND --field value. A generated file has the table of the service and a main() that calls Main.
// This is a program for a computer: it uses the heap and never runs on a device. The link is plain; a device with encryption refuses it.
#ifndef TPP_CTL_CTL_HPP_
#define TPP_CTL_CTL_HPP_

#include <functional>
#include <optional>

#include "link/drivers/serial/serial.hpp"
#include "tpp/ctl/flight.hpp"

namespace tpp::ctl {

/// How the program reaches the device.
struct Reach {
  std::function<link::Result<link::Connection>(const char* port, int& os_error)> open;  ///< Opens the port; os_error gets errno when the system refused.
  std::function<link::Status(const link::Connection&)> use;                             ///< Takes the service on the link.
  std::function<const void*()> service;                                                 ///< The service, for MethodRow::start.
};

/// Runs one command line. Returns the exit code: 0 when the call succeeded, 1 with one sentence on stderr when it did not, 2 for a wrong command line.
int Run(int argc, char** argv, const Program& program, const Reach& reach);

/// Runs one command line over a serial port, for the service that Link generated for the host.
template <class Service, link::Limits kLimits>
int Main(int argc, char** argv, const Program& program, const link::Config& config) {
  static link::Storage<kLimits> store;
  std::optional<Service> service;
  Reach reach;
  reach.open = [&config](const char* port, int& os_error) { return link::serial::Connect(store, port, config, {.os_error = &os_error}); };
  reach.use = [&service](const link::Connection& line) {
    service.emplace(Service::Use(line, typename Service::Codecs{}));
    return service->status();
  };
  reach.service = [&service]() -> const void* { return &*service; };
  return Run(argc, argv, program, reach);
}

}  // namespace tpp::ctl

#endif  // TPP_CTL_CTL_HPP_
