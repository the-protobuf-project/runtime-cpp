// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/transport/include/tpp/firmware/transport/transport.hpp transport.hpp:
 * USB or Bluetooth, chosen by the device itself: for a firmware that has both. The choice
 * is a number in the store, read at the start; a new choice counts from the next start.
 * Exactly one of the two is open at a time. Nobody can lock themselves out: when the
 * chosen one cannot start the other one is used, and in the crash loop (Life::Safe) the
 * wire comes first, so a radio that crashes the program does not take the device away. A
 * firmware with only one of the two needs none of this. @ingroup fw_transport */
#ifndef TPP_FIRMWARE_TRANSPORT_HPP_
#define TPP_FIRMWARE_TRANSPORT_HPP_

#include <cstdint>

#include "link/drivers/conn/conn.hpp"
#include "tpp/firmware/store/store.hpp"
#include "tpp/link.hpp"

namespace tpp::fw {

/// How Link reaches the device. The numbers are kept in flash, so they never change.
enum class Transport : std::uint8_t {
  Wire = 0,       ///< A serial line: the USB socket or a UART.
  Bluetooth = 1,  ///< The radio.
};

/// The choice between the wire and Bluetooth. One for a program that has both, made
/// before the link is opened; it must live as long as the program. Runner's task only.
class TransportChoice {
 public:
  /// first is what holds until somebody chooses (config/bluetooth.ini: start_with). From
  /// now on UseBluetooth means this object. @param first what holds until somebody
  /// chooses
  explicit TransportChoice(Transport first);
  /// UseBluetooth is refused again.
  ~TransportChoice();
  /// Not copyable: UseBluetooth points here.
  TransportChoice(const TransportChoice&) = delete;
  TransportChoice& operator=(const TransportChoice&) = delete;  ///< Not assignable.

  /// What the next start uses: the number in the store, or first when there is none, or
  /// it is damaged or unknown. @return what the next start uses
  Transport wanted();
  /// Keeps what the next start uses. Ok means that it is in the flash; after an error the
  /// choice is as it was. @param t the transport for the next start @return Ok when it is
  /// in the flash, else the error
  link::Status want(Transport t);
  /// What is open now; the first choice before open(). @return what is open now
  Transport used() const {
    return used_;
  }
  /// True when open() had to take the one that was not chosen. @return true when open()
  /// had to take the one that was not chosen
  bool fell_back() const {
    return fell_back_;
  }

  /// Opens the link: the chosen one, and when it cannot start the other one. safe is true
  /// in the crash loop: then the wire comes first, whatever was chosen. wire and radio
  /// each open their transport in the same storage and return the link::Result of
  /// Connect; a failed one leaves that storage empty, as Link's do. @param safe true in
  /// the crash loop @param wire the wiring of the wire @param radio the radio @return the
  /// connection, or the error
  template <class Wire, class Radio>
  link::Result<link::Connection> open(bool safe, const Wire& wire, const Radio& radio) {
    const Transport chosen = wanted();
    used_ = safe ? Transport::Wire : chosen;
    link::Result<link::Connection> conn =
        used_ == Transport::Bluetooth ? radio() : wire();
    if (!conn) {
      used_ = used_ == Transport::Bluetooth ? Transport::Wire : Transport::Bluetooth;
      conn = used_ == Transport::Bluetooth ? radio() : wire();
    }
    fell_back_ = used_ != chosen;
    return conn;
  }

 private:
  /// Its own view of the one flash store (a Store holds no value).
  Store store_;
  Transport first_;         ///< What holds until somebody chooses.
  Transport used_;          ///< What is open.
  bool fell_back_ = false;  ///< It is not the chosen one.
};

/// Chooses Bluetooth (true) or the wire (false) from the next start on; Runner::restart
/// makes that now. Ok: it is in the flash. Unsupported when this firmware does not have
/// both. @param on true for Bluetooth, false for the wire @return Ok when it is in the
/// flash, else the error
link::Status UseBluetooth(bool on);
/// True when the link of this firmware with both runs over Bluetooth now; false on the
/// wire, and in a firmware that does not have both. @return true when the link of this
/// firmware with both runs over Bluetooth now
bool OnBluetooth();

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_TRANSPORT_HPP_
