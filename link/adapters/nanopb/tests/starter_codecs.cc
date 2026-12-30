// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/adapters/nanopb/tests/starter_codecs.cc The C++ codec of one starter
 * message over the adapter, as two functions that the application's code calls: the code
 * that the size table of README.md measures for C++ (-Os, no exceptions, no RTTI). With
 * the generated Use the same CodecFor is instantiated by the service class instead.
 * @ingroup link_nanopb */
#include "acme/thermo/v1/thermo.pb.h"
#include "tpp/link/nanopb.hpp"
#include "vectors.h"

TPP_LINK_NANOPB_CODEC_FOR(acme_thermo_v1_PublishReadingRequest,
                          acme_thermo_v1_PublishReadingRequest, PUBLISH_MAX_SIZE);

// NOLINTBEGIN(misc-use-internal-linkage): the size table of README.md reads these
// symbols.
/** Encodes a PublishReadingRequest into out; the size, or the error. */
tpp::link::Result<std::size_t> starter_encode(
    const acme_thermo_v1_PublishReadingRequest& m, std::span<std::byte> out) {
  return tpp::link::CodecFor<acme_thermo_v1_PublishReadingRequest>::encode(m, out);
}

/** Decodes a PublishReadingRequest from in. */
tpp::link::Result<acme_thermo_v1_PublishReadingRequest> starter_decode(
    std::span<const std::byte> in) {
  return tpp::link::CodecFor<acme_thermo_v1_PublishReadingRequest>::decode(in);
}
// NOLINTEND(misc-use-internal-linkage)
