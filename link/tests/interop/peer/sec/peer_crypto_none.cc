// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/sec/peer_crypto_none.cc The crypto interface of a peer
 * built without the host test provider (no Mbed TLS folder, or the core without
 * --//link:security=true): none. @ingroup link_tests */
#include "link/tests/interop/peer/sec/peer_sec.h"

namespace tpp_interop {

/// None: this build has no crypto provider.
const tpp_link_crypto* ProviderCrypto() {
  return nullptr;
}

}  // namespace tpp_interop
