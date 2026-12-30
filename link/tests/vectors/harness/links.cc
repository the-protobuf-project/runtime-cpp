// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/links.cc links.cc: "link" keys of vectors.md section
 * 2, with their value checks. @ingroup link_tests */
#include "link/tests/vectors/harness/links.h"

namespace linkvec {
namespace {

/// A number key of a "link" line and the field of LinkKeys it sets.
struct U32Key {
  const char* name;
  std::uint32_t LinkKeys::* field;
};

const U32Key kNumbers[] = {
    {"max_packet", &LinkKeys::max_packet},
    {"mtu", &LinkKeys::mtu},
    {"channels", &LinkKeys::channels},
    {"max_message", &LinkKeys::max_message},
    {"rx_slots", &LinkKeys::rx_slots},
    {"tx_slots", &LinkKeys::tx_slots},
    {"max_calls", &LinkKeys::max_calls},
    {"frag_window", &LinkKeys::frag_window},
    {"ack_timeout", &LinkKeys::ack_timeout},
    {"retries", &LinkKeys::retries},
    {"reassembly_timeout", &LinkKeys::reassembly_timeout},
    {"setup_timeout", &LinkKeys::setup_timeout},
    {"names", &LinkKeys::names},
    {"stream_window", &LinkKeys::stream_window},
};

/// A flag key of a "link" line and the field of LinkKeys it sets.
struct BoolKey {
  const char* name;
  bool LinkKeys::* field;
};

const BoolKey kFlags[] = {
    {"boundaries", &LinkKeys::boundaries},
    {"integrity", &LinkKeys::integrity},
    {"ordered", &LinkKeys::ordered},
    {"reliable", &LinkKeys::reliable},
};

// Splits "a,b,c" at the commas; an empty piece is kept (and rejected by the caller).
std::vector<std::string> Split(const std::string& text) {
  std::vector<std::string> parts(1);
  for (const char c : text) {
    if (c == ',') {
      parts.emplace_back();
    } else {
      parts.back().push_back(c);
    }
  }
  return parts;
}

}  // namespace

/// Applies a key of protected sessions (security, key_id, keys); false with a message in
/// *error for another key or a bad value.
bool ApplySecurityKey(const std::string& key, const std::string& value, LinkKeys* keys,
                      std::string* error) {
  std::uint32_t n = 0;
  if (key == "security") {
    if (value != "off" && value != "required") {
      *error = "link key security: expected off or required, got '" + value + "'";
      return false;
    }
    keys->secure = value == "required";
    return true;
  }
  if (key == "key_id") {
    if (!ParseDec32(value, &n) || n > 255) {
      *error = "link key key_id: expected a decimal number 0 to 255, got '" + value + "'";
      return false;
    }
    keys->key_id = n;
    return true;
  }
  if (key == "keys") {
    keys->keys.clear();
    for (const std::string& part : Split(value)) {
      const std::size_t colon = part.find(':');
      Bytes b;
      if (colon == std::string::npos || !ParseDec32(part.substr(0, colon), &n) ||
          n > 255 || part.size() - colon - 1 != 64 ||
          !ParseBytes(part.substr(colon + 1), &b) || b.size() != 32) {
        *error =
            "link key keys: expected ID:KEY (ID 0 to 255, KEY 64 hex digits) joined by "
            "commas, got '" +
            value + "'";
        return false;
      }
      keys->keys.emplace_back(n, b);
    }
    return true;
  }
  *error = "unknown link key '" + key + "'";
  return false;
}

/// Applies one key=value of a "link" line to keys; false with a message in *error for an
/// unknown key or a bad value.
bool ApplyLinkKey(const std::string& key, const std::string& value, LinkKeys* keys,
                  std::string* error) {
  for (const U32Key& k : kNumbers) {
    if (key == k.name) {
      if (!ParseDec32(value, &(keys->*k.field))) {
        error->assign("link key ")
            .append(key)
            .append(": expected a decimal number up to 4294967295, got '")
            .append(value)
            .append("'");
        return false;
      }
      return true;
    }
  }
  for (const BoolKey& k : kFlags) {
    if (key == k.name) {
      if (value != "0" && value != "1") {
        error->assign("link key ")
            .append(key)
            .append(": expected 0 or 1, got '")
            .append(value)
            .append("'");
        return false;
      }
      keys->*k.field = value == "1";
      return true;
    }
  }
  if (key == "schema") {
    if (!ParseHex32(value, &keys->schema)) {
      *error = "link key schema: expected 8 upper-case hex digits, got '" + value + "'";
      return false;
    }
    return true;
  }
  if (key == "digests") {
    keys->digests.clear();
    if (value == "-") {
      return true;
    }
    for (const std::string& part : Split(value)) {
      std::uint32_t d = 0;
      if (!ParseHex32(part, &d)) {
        *error = "link key digests: expected 8-hex-digit values joined by commas, got '" +
                 value + "'";
        return false;
      }
      keys->digests.push_back(d);
    }
    return true;
  }
  if (key == "codecs") {
    keys->codecs.clear();
    for (const std::string& part : Split(value)) {
      std::uint32_t id = 0;
      if (!ParseDec32(part, &id) || id > 255) {
        *error = "link key codecs: expected codec ids 0..255 joined by commas, got '" +
                 value + "'";
        return false;
      }
      keys->codecs.push_back(static_cast<std::uint8_t>(id));
    }
    return true;
  }
  return ApplySecurityKey(key, value, keys, error);
}

/// Checks the keys of a finished "link" configuration that depend on each other (digests
/// need names+1 entries).
bool CheckLinkKeys(const LinkKeys& keys, std::string* error) {
  if (!keys.digests.empty() &&
      keys.digests.size() != static_cast<std::size_t>(keys.names) + 1) {
    *error = "link: digests has " + std::to_string(keys.digests.size()) +
             " values, names=" + std::to_string(keys.names) + " needs " +
             std::to_string(static_cast<std::size_t>(keys.names) + 1);
    return false;
  }
  return true;
}

}  // namespace linkvec
