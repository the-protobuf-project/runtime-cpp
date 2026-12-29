// The crypto interface of a peer built without the host test provider (no Mbed TLS folder, or the core without --//link:security=true): none.
#include "link/tests/interop/peer/sec/peer_sec.h"

namespace tpp_interop {

const tpp_link_crypto* ProviderCrypto() { return nullptr; }

}  // namespace tpp_interop
