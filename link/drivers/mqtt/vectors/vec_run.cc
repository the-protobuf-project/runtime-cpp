// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/vectors/vec_run.cc
 * The runner of the function cases of mqtt.linkvec (docs/vectors.md of the link
 * repository, "Function cases of the MQTT 5 binding"): reads the file given as the
 * argument, runs every function line against the rules of rules.h and prints FAIL lines
 * and a total. Exit 0 when all pass, 1 when one fails, 2 for a usage or a file error.
 * Usage: vec_run FILE
 * @ingroup link_mqtt */
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "link/drivers/mqtt/src/rules.h"
#include "tpp/link/codes.h"

namespace {

using Args = std::map<std::string, std::string>;

/// The bytes of a hex string; "-" is no bytes.
std::vector<uint8_t> unhex(const std::string& s) {
  std::vector<uint8_t> v;
  for (size_t i = 0; s != "-" && i + 1 < s.size(); i += 2) {
    v.push_back(static_cast<uint8_t>(std::strtoul(s.substr(i, 2).c_str(), nullptr, 16)));
  }
  return v;
}

/// The n bytes at d as upper-case hex, as the vectors write them.
std::string hex(const uint8_t* d, size_t n) {
  static const char kDigits[] = "0123456789ABCDEF";
  std::string s;
  for (size_t i = 0; i < n; i++) {
    s += {kDigits[d[i] >> 4], kDigits[d[i] & 15]};
  }
  return s;
}

/// The direction of a vector's "dir" argument.
uint32_t dir_of(const Args& a) {
  return a.at("dir") == "from-device" ? TPP_LINK_MQTT_FROM_DEVICE
                                      : TPP_LINK_MQTT_TO_DEVICE;
}

/// The number of argument k, decimal or 0x hex.
uint32_t num(const Args& a, const char* k) {
  return static_cast<uint32_t>(std::strtoul(a.at(k).c_str(), nullptr, 0));
}

/// Vector "topic": the topic of a prefix, a device and a direction, in hex, or the error
/// the vector expects.
std::string topic(const Args& a) {
  const std::vector<uint8_t> prefix = unhex(a.at("prefix")), dev = unhex(a.at("device"));
  uint8_t out[512];
  uint32_t n = 0;
  if (tpp_link_mqtt_topic(prefix.data(), static_cast<uint32_t>(prefix.size()), dev.data(),
                          static_cast<uint32_t>(dev.size()), dir_of(a), out, sizeof out,
                          &n) != TPP_LINK_OK) {
    return "ERROR";
  }
  return hex(out, n);
}

/// Vector "parse_topic": the device part of a topic in hex, or why the prefix or the
/// topic is refused.
std::string parse_topic(const Args& a) {
  const std::vector<uint8_t> prefix = unhex(a.at("prefix")), t = unhex(a.at("topic"));
  uint32_t off = 0, n = 0;
  if (tpp_link_mqtt_check_prefix(prefix.data(), static_cast<uint32_t>(prefix.size())) !=
      TPP_LINK_OK) {
    return "PREFIX NOT VALID";
  }
  if (tpp_link_mqtt_parse_topic(prefix.data(), static_cast<uint32_t>(prefix.size()),
                                t.data(), static_cast<uint32_t>(t.size()), dir_of(a),
                                &off, &n) != TPP_LINK_OK) {
    return "ERROR";
  }
  return hex(t.data() + off, n);
}

/// Vector "unit_size": the largest link unit that a broker's limits leave room for, or
/// DOWN or INVALID_ARGUMENT.
std::string unit_size(const Args& a) {
  uint32_t u = 0;
  const bool has_p = a.at("p") != "-";
  const int32_t rc = tpp_link_mqtt_unit_size(num(a, "c"), has_p, has_p ? num(a, "p") : 0,
                                             num(a, "topic"), num(a, "props"), &u);
  return rc == TPP_LINK_OK            ? std::to_string(u)
         : rc == TPP_LINK_MQTT_E_DOWN ? "DOWN"
                                      : "INVALID_ARGUMENT";
}

/// Vector "inflight": how many messages may wait for their PUBACK under the broker's
/// Receive Maximum, or PROTOCOL_ERROR.
std::string inflight(const Args& a) {
  uint32_t n = 0;
  const bool has = a.at("rm") != "-";
  const int32_t rc = tpp_link_mqtt_inflight(has, has ? num(a, "rm") : 0, &n);
  return rc == TPP_LINK_OK ? std::to_string(n) : "PROTOCOL_ERROR";
}

/** Runs one function line; returns the result in the words of the file. */
std::string run(const std::string& fn, const Args& a) {
  if (fn == "mqtt_topic") {
    return topic(a);
  }
  if (fn == "mqtt_parse_topic") {
    return parse_topic(a);
  }
  if (fn == "mqtt_unit_size") {
    return unit_size(a);
  }
  if (fn == "mqtt_inflight") {
    return inflight(a);
  }
  return "UNKNOWN FUNCTION";
}

}  // namespace

/// Runs every line of the vector file and compares the result; 1 when one failed, 2 when
/// the file cannot be read.
int main(int argc, char* const* argv) {
  std::ifstream in(argc == 2 ? argv[1] : "");
  if (!in) {
    std::fprintf(stderr, "usage: vec_run FILE (the file could not be read)\n");
    return 2;
  }
  std::map<std::string, int> total;
  std::string line, name;
  int cases = 0, failed = 0, lines = 0;
  while (std::getline(in, line)) {
    if (line.rfind("case ", 0) == 0) {
      name = line.substr(5);
      cases++;
    }
    if (line.rfind("  mqtt_", 0) != 0) {
      continue;
    }
    const size_t arrow = line.find(" -> ");
    std::stringstream head(line.substr(2, arrow - 2));
    std::string fn, tok;
    Args a;
    head >> fn;
    while (head >> tok) {
      a[tok.substr(0, tok.find('='))] = tok.substr(tok.find('=') + 1);
    }
    const std::string want = line.substr(arrow + 4), got = run(fn, a);
    total[fn]++;
    lines++;
    if (got != want) {
      failed++;
      std::printf("FAIL %s: %s\n  want: %s\n  got:  %s\n", name.c_str(), fn.c_str(),
                  want.c_str(), got.c_str());
    }
  }
  for (const auto& p : total) {
    std::printf("  %s: %d\n", p.first.c_str(), p.second);
  }
  std::printf("mqtt.linkvec: %d cases, %d function lines, %d failed\n", cases, lines,
              failed);
  return failed || lines == 0 ? 1 : 0;
}
