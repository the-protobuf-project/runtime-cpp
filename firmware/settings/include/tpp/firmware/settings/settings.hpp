// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/include/tpp/firmware/settings/settings.hpp settings.hpp: the
 * settings of a product: a table of rows that a generator writes from the proto message
 * Settings, and their values in the store. The values are one record under one key, the
 * bytes of the message itself, with only the fields that somebody wrote: a setting that
 * nobody wrote has the default of the running program. @ingroup fw_settings */
#ifndef TPP_FIRMWARE_SETTINGS_HPP_
#define TPP_FIRMWARE_SETTINGS_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/firmware/claim/claim.hpp"
#include "tpp/firmware/common/hook.hpp"
#include "tpp/firmware/settings/settings_gate.hpp"
#include "tpp/firmware/store/store.hpp"
#include "tpp/firmware/settings/write_budget.hpp"

namespace tpp::fw {

/// One setting: a field of the message Settings.
struct SettingRow {
  std::int32_t number = 0;               ///< The field number.
  SettingKind kind = SettingKind::None;  ///< Its type.
  bool secret = false;                   ///< It may be written and is never told.
  /// The smallest value; for bytes the shortest length.
  std::int64_t min = 0;
  /// The largest value; for bytes the longest length, at most 16.
  std::int64_t max = 0;
  /// The default. Bytes have none: they are empty until somebody writes them.
  std::int64_t fallback = 0;
};

/// The number of the library's own setting, there when the device has a claim: how long
/// the claim button is held to give the claim up, in milliseconds (unsigned_value,
/// kClaimHoldMinMs to kClaimHoldMaxMs). Protobuf keeps 19000 to 19999 for itself, so no
/// field of a product can have it.
inline constexpr std::int32_t kSettingClaimHold = 19000;

/// All settings of the product as they would be: what the application is asked about
/// before a change is kept.
class NextSettings {
 public:
  /// The settings of rows with the values of record, the bytes of a message Settings.
  /// Both must outlive this. @param rows the rows of the settings @param record the bytes
  /// of a message Settings
  constexpr NextSettings(std::span<const SettingRow> rows,
                         std::span<const std::byte> record)
      : rows_(rows), record_(record) {}
  /// The value that a setting would have, a secret one too. Kind None for a number that
  /// is no setting of the product. @param number the number of the setting @return the
  /// value
  SettingValue value(std::int32_t number) const;
  /// The same of a number, an enum or a flag (0 or 1); 0 when it is none. @param setting
  /// the number of the setting @return the value, 0 when it is none
  std::int64_t number(std::int32_t setting) const {
    return value(setting).number;
  }

 private:
  std::span<const SettingRow> rows_;   ///< The settings of the product.
  std::span<const std::byte> record_;  ///< The fields that are not at their defaults.
};

/// The settings. One for a program, used by the runner's task only.
class Settings final : public SettingsGate {
 public:
  /// The most settings of a product; rows after them are left out.
  static constexpr std::size_t kMaxRows = 63;

  /// The settings of rows, in the order of their numbers, kept in store. Both must
  /// outlive the settings. @param store the store @param rows the rows of the settings
  explicit constexpr Settings(Store& store, std::span<const SettingRow> rows = {})
      : store_(store),
        rows_(rows.first(rows.size() < kMaxRows ? rows.size() : kMaxRows)) {}
  /// Joins the claim. Until it is kept in the store every setting has its default and
  /// none can be changed, so no owner gets the values of another one. It also adds the
  /// hold time as the setting kSettingClaimHold. The owner flag is no setting and is
  /// never reached from here. @param claim the claim
  void claim_by(Claim& claim) {
    claim_ = &claim;
    claim.on_wipe([this](bool wiped) { wiped ? forget() : fresh(); });
  }
  /// Calls hook after each change that is in the store, with the number of the setting,
  /// or 0 after a reset. @param hook gets the number of each setting that changed
  void on_change(const Hook<std::int32_t>& hook) {
    hook_ = hook;
  }
  /// Calls ask(app, next) before a write is kept, and when the store is read: a "no"
  /// refuses the write, and stored values that are refused give every setting its
  /// default. A reset is not asked about, so ask must say yes to the defaults: else a
  /// reset leaves the application with settings that it refuses, and a write that changes
  /// only one of them may be refused too. When two settings depend on each other, the
  /// order of the writes counts: each step must be one that ask allows. The hold time of
  /// the claim is not asked about. ask may read the settings, not change them. Before the
  /// first use of the settings. @param ask asked before a write is kept @param app passed
  /// to ask
  void allow_by(bool (*ask)(void* app, const NextSettings& next), void* app) {
    ask_ = ask;
    app_ = app;
    state_ = Record::Unread;
  }

  /// The value that holds now, a secret one too: for the application. Kind None for a
  /// number that is no setting. A store that fails gives the last value that was known,
  /// or the default. @param number the number of the setting @return the value
  SettingValue value(std::int32_t number) override;
  /// The value of a setting that is a number, an enum or a flag (0 or 1); 0 when it is
  /// none. @param setting the number of the setting @return the value, 0 when it is none
  std::int64_t number(std::int32_t setting) {
    return value(setting).number;
  }

  /// The next setting. @param number the number of a setting @return the next setting
  std::int32_t after(std::int32_t number) const override;
  /// May its value be told? @param number the number of the setting @return true when its
  /// value is never told
  bool secret(std::int32_t number) const override;
  /// The value for a host. @param number the number of the setting @param out receives
  /// the value @return how the read ended
  Ending read(std::int32_t number, SettingValue& out) override;
  /// Checks and keeps a value. @param number the number of the setting @param value the
  /// value @return how the write ended
  Ending write(std::int32_t number, const SettingValue& value) override;
  Ending reset() override;  ///< Back to the defaults. @return how the reset ended
  /// The time, for the allowance of flash writes. @param now the time now, in ms
  void clock(std::uint64_t now) override {
    budget_.clock(now);
  }
  /// When it wants the time again. @return when it wants the time again
  std::uint64_t clock_due() const override {
    return budget_.due();
  }
  /// The allowance of flash writes, which the grant shares (grants.hpp). @return it
  WriteBudget& budget() {
    return budget_;
  }
  /// A change that was not told. @return the number of a setting that changed and was not
  /// told, or 0
  std::int32_t changed() const override;
  /// It was told now. @param number the number of the setting
  void told(std::int32_t number) override;
  /// The failures of the store. @return how many times the store failed
  std::uint32_t failures() const override {
    return store_.failures();
  }

 private:
  /// What is known of the record in the store.
  enum class Record : std::uint8_t {
    Unread,   ///< Not read yet.
    Good,     ///< Read, and its values count.
    Damaged,  ///< Read, and it is damaged: the defaults hold.
    Failed,   ///< The store failed: what it holds is not known.
    Newer,    ///< Kept by a newer firmware: the defaults hold.
  };
  /// The place of number in the rows, or kNone. @param number the number of the setting
  /// @return its place, or kNone
  std::size_t find(std::int32_t number) const;
  /// True when the settings in the store count: there is no claim, or it is kept. @return
  /// true when they count
  bool open() {
    return claim_ == nullptr || claim_->kept();
  }
  /// Reads the record again after a failure. A value that is another one now is told as a
  /// change: a write that ended with an error may have reached the flash.
  void again();
  /// Tells what is different from the values of the record before, which has the size
  /// had. @param before the record before
  void compare(std::span<const std::byte> before);
  /// Another owner's time begins: what was known of the store does not count.
  void fresh();
  /// Reads the record when it was not read, and again after a failure when retry is true.
  /// @param retry read again after a failure
  void load(bool retry);
  /// Asks the application, when it wants to be asked, whether it can run with this
  /// record. @param record the record @return true when it can, or when it does not want
  /// to be asked
  bool allowed(std::span<const std::byte> record);
  /// True when the value of row that holds now is in the flash, so that writing it again
  /// changes nothing. A default that nobody wrote is not: an update may change it.
  /// @param row the setting @return true when the flash has its value
  bool settled(const SettingRow& row) const;
  /// What the state of the record means for the one who reads. @return Ok, or what is
  /// wrong with the record
  Ending health() const;
  /// Reads the hold time of the claim; with retry true a store that failed is asked
  /// again. @param out receives the hold time @param retry ask a store that failed again
  /// @return how the read ended
  Ending read_hold(SettingValue& out, bool retry);
  /// The stored values are gone: every setting has its default, and that is told.
  void forget();
  /// Checks and keeps the hold time of the claim. @param value the new hold time @return
  /// how the write ended
  Ending write_hold(const SettingValue& value);
  /// Makes the record of the rows with one new value in out. Its size, or 0 when it is
  /// too large. @param at the place of the row
  /// @param value its new value @param out where the record is made @return the size of
  /// the record, or 0
  std::uint32_t build(std::size_t at, const SettingValue& value,
                      std::span<std::byte> out) const;
  /// A setting has another value: the event waits, and the application hears of it.
  /// @param at the place of the row, or kHoldBit @param number the number of the setting
  void note(std::size_t at, std::int32_t number);

  static constexpr std::size_t kNone = SIZE_MAX;  ///< No row.
  /// The bit of the hold time in waiting_.
  static constexpr std::size_t kHoldBit = kMaxRows;
  Store& store_;                      ///< Where the values are.
  std::span<const SettingRow> rows_;  ///< The settings of the product.
  /// The claim whose hold time is a setting, or null.
  Claim* claim_ = nullptr;
  /// What the application does after a change.
  Hook<std::int32_t> hook_;
  /// What the application says before a change, or null.
  bool (*ask_)(void*, const NextSettings&) = nullptr;
  void* app_ = nullptr;  ///< Its first argument.
  bool asking_ = false;  ///< The application is asked now.
  /// The application refused what the store holds: the defaults hold.
  bool refused_ = false;
  WriteBudget budget_;  ///< The allowance of flash writes.
  /// One bit for each row whose event waits.
  std::uint64_t waiting_ = 0;
  std::uint32_t size_ = 0;         ///< The bytes of the record.
  Record state_ = Record::Unread;  ///< What is known of it.
  /// The record: the bytes of the message Settings.
  std::byte record_[Store::kMaxValue]{};
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_SETTINGS_HPP_
