// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/sec/peer_crypto_mbed.cc The crypto interface of a peer
 * built with the host test provider (link/tests/security/provider): a test provider, not
 * a product one. @ingroup link_tests */
#include "link/tests/interop/peer/sec/peer_sec.h"
#include "provider.h"

namespace tpp_interop {

/// The crypto of the host test provider.
const tpp_link_crypto* ProviderCrypto() {
  return tpp_test_crypto();
}

}  // namespace tpp_interop
