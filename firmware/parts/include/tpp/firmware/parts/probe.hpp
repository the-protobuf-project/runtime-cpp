// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/parts/include/tpp/firmware/parts/probe.hpp probe.hpp: a name and a way to ask one part whether its last hardware call worked, for a service that reports faulty parts. The parts themselves know nothing of it. @ingroup fw_parts */
#ifndef TPP_FIRMWARE_PROBE_HPP_
#define TPP_FIRMWARE_PROBE_HPP_

#include <cstdint>

namespace tpp::fw {

/// One part to ask.
struct PartProbe {
  const char* name = "";                           ///< The name of the part in firmware.yaml.
  const void* part = nullptr;                      ///< The part.
  std::int32_t (*status)(const void*) = nullptr;   ///< Gives 0, or the negative Link code of its last hardware call.
};

/// The probe of a part. A part with no status() is always fine. The part must outlive the probe. @param name the name of the part @param part the part, which must outlive the probe @return the probe
template <class P>
constexpr PartProbe Probe(const char* name, const P& part) {
  return PartProbe{name, &part, [](const void* p) -> std::int32_t {
                     if constexpr (requires(const P& x) { x.status(); }) {
                       return static_cast<const P*>(p)->status();
                     } else {
                       (void)p;
                       return 0;
                     }
                   }};
}

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_PROBE_HPP_
