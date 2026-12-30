// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/make.hpp
 * What every C++ factory of a driver (udp.hpp, serial.hpp, memory.hpp) is made of: the
 * driver binds its transport in the storage (its attach function in C), then the facts
 * are checked and the Link is built in the storage. Not for applications: call the
 * factory of the driver.
 * @ingroup link_conn */
#ifndef TPP_LINK_DRIVERS_CONN_MAKE_HPP_
#define TPP_LINK_DRIVERS_CONN_MAKE_HPP_

#include "link/drivers/conn/conn.hpp"

namespace tpp::link::detail {

/**
 * The part of every factory after its driver bound the transport in storage.conn():
 checks the facts (the required ORDERED and RELIABLE bits; Link adds framing and
 * checksum, so those are never required, but without Limits::stream there is no frame
 buffer for a byte stream) and builds the link. The missing bits go to *missing
 * when it is not null. The link gets config.nonce as it is, or fallback, the default of
 the driver (a driver gives BoardNonce of link/drivers/shared/board_nonce.hpp: the board's
 source, or null), when
 * that is null; with neither, nothing is made up: LinkBase::pump starts no handshake
 (nonce_status() is InvalidArgument) and neither does the events hook of
 * Connection::pump, which keeps the UP. On any failure the transport is closed again and
 the storage is empty.
 @param storage the caller memory the object is built in @param config the configuration
 @param fallback the driver's nonce source @param required the TPP_LINK_T_* facts the link
 needs @param missing receives the facts that are missing, or null @return the connection,
 or the error as above */
template <Limits L>
Result<Connection> Adopt(Storage<L>& storage, const Config& config,
                         std::uint32_t (*fallback)(), std::uint32_t required,
                         std::uint32_t* missing) {
  const tpp_link_transport_ops& ops = storage.conn().ops;
  if (missing != nullptr) {
    *missing = 0;
  }
  std::uint32_t lacking =
      required & (TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE) & ~ops.flags;
  if ((ops.flags & TPP_LINK_T_BOUNDARIES) == 0 && !L.stream) {
    lacking |= TPP_LINK_T_BOUNDARIES;  // no frame buffer was reserved
  }
  if (lacking != 0) {
    if (missing != nullptr) {
      *missing = lacking;
    }
    storage.release();
    return Status::Unsupported;
  }
  OpsTransport t(ops);
  Facts facts = t.facts();
  if (facts.mtu > L.mtu) {
    facts.mtu = L.mtu;
  }
  Config given =
      config;  // the factory's own copy: the driver's default fills a missing source
  if (given.nonce == nullptr) {
    given.nonce = fallback;
  }
  Status why = Status::Ok;
  if (storage.build(given, facts, why) == nullptr) {
    storage.release();
    return why;
  }
  return Connection(&storage);
}

/**
 * A factory: refuses a storage that is in use (BadState), lets attach(conn) bind the
 transport of the driver (it returns a TPP_LINK_* code and leaves the conn as
 * it was when it fails), then does Adopt with fallback. *missing (when not null) is zero
 unless Unsupported names the bits.
 @param storage the caller memory the object is built in @param config the configuration
 @param fallback the driver's nonce source @param require the TPP_LINK_T_* facts the link
 needs @param missing receives the facts that are missing, or null @param attach binds the
 transport of the driver in the conn @return the connection, or the error as above */
template <Limits L, class Attach>
Result<Connection> Make(Storage<L>& storage, const Config& config,
                        std::uint32_t (*fallback)(), std::uint32_t require,
                        std::uint32_t* missing, Attach attach) {
  if (missing != nullptr) {
    *missing = 0;
  }
  if (storage.in_use()) {
    return Status::BadState;
  }
  const std::int32_t rc = attach(storage.bare());
  if (rc != TPP_LINK_OK) {
    return Status::from_c(rc);
  }
  return Adopt(storage, config, fallback, require, missing);
}

}  // namespace tpp::link::detail

#endif  // TPP_LINK_DRIVERS_CONN_MAKE_HPP_
