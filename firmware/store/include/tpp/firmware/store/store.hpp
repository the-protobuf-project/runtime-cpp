// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/store/include/tpp/firmware/store/store.hpp store.hpp: values that
 * survive a restart: the settings, the owner flag. It puts a version, a length and a
 * check value around the bytes that tpp/hw_store.h keeps, so a damaged value is seen and
 * never used. Nothing here stops the board: a value that cannot be read leaves the
 * caller's default in place, and the answer says why. Fixed sizes, no heap. A build that
 * uses no Store links none of this. @ingroup fw_store */
#ifndef TPP_FIRMWARE_STORE_HPP_
#define TPP_FIRMWARE_STORE_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/hw_store.h"
#include "tpp/link.hpp"

namespace tpp::fw {

/// The keys of the library. A number is never used again for something else. An
/// application takes its own from kFirstAppKey on; a key that this firmware does not know
/// is left alone, so a value of another version is still there when that version comes
/// back.
enum StoreKey : std::uint32_t {  // NOLINT(performance-enum-size): a key is a 32-bit
                                 // number of the store, and an application's go past 16
                                 // bits
  kKeySettings = 1,              ///< The message Settings of the product, one value.
  kKeyOwner = 2,                 ///< The owner flag of the claim (claim.hpp).
  /// How long the claim button must be held, in milliseconds, 4 bytes.
  kKeyClaimHold = 3,
  /// Whether Link runs over a wire or over Bluetooth in a firmware that has both
  /// (transport.hpp), 4 bytes.
  kKeyTransport = 4,
  /// The feature grant of the device (grants.hpp), its 128 bytes as received. A factory
  /// reset keeps it.
  kKeyGrant = 5,
  /// The first key of an application. The store keeps room for the values above, so its
  /// keys are refused before that room is used.
  kFirstAppKey = TPP_HW_STORE_APP_KEY,
  kLastRememberedKey = 1999,  ///< The last one of those below.
  /// 1000 and the number of a field: the values of the product's message Remembered
  /// (remembered.hpp), up to 1999. An application's own keys stay out of 1000 to 1999.
  kFirstRememberedKey = 1000,
};

/// What load() found.
enum class Found : std::uint8_t {
  Value,    ///< A good value; it was copied.
  Nothing,  ///< No value: normal on a new device.
  Damaged,  ///< Bytes that fail their check: the default holds until the next save.
  /// A record format this firmware does not know: ignored and kept, the default holds.
  Newer,
  Failed,  ///< The store itself cannot be read (Store::last_error says why).
};

/// The answer of load(): what was found and how long the stored value is, which may be
/// more or less than the room the caller gave.
struct Loaded {
  Found found = Found::Nothing;  ///< What was found.
  /// The size of the stored value in bytes; 0 unless found is Value.
  std::uint32_t size = 0;
  /// True when a value was copied. @return true when a value was copied
  bool ok() const {
    return found == Found::Value;
  }
};

/// The store of the device. One for a program, used by the runner's task only. It holds
/// no copy of a value, only what went wrong.
class Store {
 public:
  /// The largest value: what the chip keeps, less the 6 bytes of the record.
  static constexpr std::uint32_t kMaxValue = 234;
  /// The first byte of a record: version, length, the value, CRC-32.
  static constexpr std::uint8_t kRecordVersion = 1;

  /// Reads the value of key into out, which holds the caller's defaults. A shorter value
  /// (older firmware wrote it) fills the front and leaves the defaults behind it; of a
  /// longer one (newer firmware) the front is taken. Anything but Found::Value leaves out
  /// as it was. @param key the key @param out holds the defaults and receives the value
  /// @return what was read
  Loaded load(std::uint32_t key, std::span<std::byte> out);
  /// Keeps value under key. When it returns Ok the value is in flash; a value equal to
  /// the stored one is not written again. WouldBlock when the store is full (for the key
  /// of an application: when only the room for the library's own values is left),
  /// TooLarge above kMaxValue, else the code of the chip; the old value then stays. After
  /// an error of the chip the store is read again: when the new value is there after all,
  /// the answer is Ok, and the failure is counted. @param key the key @param value the
  /// value @return Ok when the value is in flash, else why not
  link::Status save(std::uint32_t key, std::span<const std::byte> value);
  /// Removes the value of key; Ok also when there was none, and when the chip gave an
  /// error but the value is gone. @param key the key @return Ok, or the error
  link::Status erase(std::uint32_t key);

  /// Removes every value from key first to key last, also those that this firmware does
  /// not know. Ok when none is left; else the first error, and the rest is still there.
  /// @param first the first key @param last the last key @return Ok when none is left,
  /// else the first error
  link::Status erase_range(std::uint32_t first, std::uint32_t last);
  /// As look, for the keys from first to last: Value when at least one of them has a
  /// value. @param first the first key @param last the last key @return Value when at
  /// least one has a value, Nothing, or Failed
  Found look_range(std::uint32_t first, std::uint32_t last) const;

  /// Whether key has a value, without reading it: Value (good or not), Nothing, or Failed
  /// when the store cannot say. It counts no failure. @param key the key @return Value,
  /// Nothing, or Failed when the store cannot say
  Found look(std::uint32_t key) const;
  /// True when key has a value, good or not, or when the store cannot say. It counts no
  /// failure. @param key the key @return true when key has a value, good or not, or when
  /// the store cannot say
  bool holds(std::uint32_t key) const {
    return look(key) != Found::Nothing;
  }

  /// Reads a number into value, which holds the default; anything but Found::Value leaves
  /// it as it was, and so does a value longer than 4 bytes. @param key the key
  /// @param value holds the default and receives the number @return Value when a number
  /// was read
  Found load_number(std::uint32_t key, std::uint32_t& value);
  /// Reads a number, or gives fallback when there is none, or it is damaged, or longer
  /// than 4 bytes. @param key the key @param fallback the number when there is none
  /// @return the number, or fallback
  std::uint32_t load_u32(std::uint32_t key, std::uint32_t fallback);
  /// Keeps a number, as 4 bytes, the low byte first. @param key the key @param value the
  /// number @return Ok, or the error
  link::Status save_u32(std::uint32_t key, std::uint32_t value);

  /// How many times a value was damaged, or the chip refused to read, write or remove
  /// one, since the start (the health reply's store_failures). @return how many times a
  /// value was damaged, or the chip refused to read, write or remove one, since the start
  /// (the health reply's store_failures)
  std::uint32_t failures() const {
    return failures_;
  }
  /// The last code that the chip refused with (Ok when it never did). @return the last
  /// code the chip refused with
  link::Status last_error() const {
    return last_;
  }

 private:
  /// Counts a failure of the chip and gives its code. @param code the code of the chip
  /// @return the code as a status
  link::Status fail(std::int32_t code);
  std::uint32_t failures_ = 0;  ///< Failures seen.
  link::Status last_;           ///< The last code of the chip.
};

/// CRC-32 (the one of Ethernet and zlib) over bytes. @param bytes the bytes @return the
/// CRC-32
std::uint32_t Crc32(std::span<const std::byte> bytes);

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_STORE_HPP_
