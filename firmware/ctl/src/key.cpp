// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/key.cpp key.cpp: a key file. @ingroup fw_ctl */
#include "tpp/ctl/key.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace tpp::ctl {

std::string ReadKey(const char* path, Key& key) {
#if TPP_CTL_ENCRYPTION
  std::FILE* file = std::fopen(path, "r");
  if (file == nullptr) {
    return "cannot read the key file";
  }
  char text[67]{};
  std::size_t n = std::fread(text, 1, sizeof text - 1, file);
  std::fclose(file);
  while (n > 64 && (text[n - 1] == '\n' || text[n - 1] == '\r')) {
    text[--n] = 0;
  }
  if (n != 64 || std::strspn(text, "0123456789abcdefABCDEF") != 64) {
    return "the key file must hold 64 hex digits and nothing else";
  }
  for (std::size_t i = 0; i < sizeof key.bytes; ++i) {
    const char pair[3] = {text[2 * i], text[2 * i + 1], 0};
    key.bytes[i] = static_cast<std::uint8_t>(std::strtoul(pair, nullptr, 16));
  }
  key.given = true;
  return "";
#else
  (void)path, (void)key;
  return "this program was built without encryption, so it cannot use a key: build it "
         "with enabled = yes in config/encryption.ini (or with "
         "-DTPP_LINK_SECURITY=ON)";
#endif
}

}  // namespace tpp::ctl
