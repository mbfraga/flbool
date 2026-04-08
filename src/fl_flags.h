// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the MIT license.
//
// Author: Martin B. Fraga

#pragma once

#include <cstdint>
#include <initializer_list>

namespace flbool {

using StorageType = std::uint8_t;

/// 8-bit storage flag. We don't need more so let's leave it like this. Can be
/// extended in the future to support more
class Flags {
 public:
  static constexpr int MaxFlags = 8;
  using StorageType = std::uint8_t;

  constexpr Flags() noexcept : mFlags(0) {}

  /// Constructs Flags with your flags
  explicit constexpr Flags(
      std::initializer_list<std::size_t> flag_indices) noexcept
      : mFlags(0) {
    for (auto idx : flag_indices) {
      if (idx < MaxFlags) {
        mFlags |= (StorageType(1) << idx);
      }
    }
  }

  /// Construct from a single index (flag)
  static Flags fromIndex(std::size_t index) { return Flags({index}); }

  /// Construct from indicies (your flags)
  static Flags fromIndicies(std::initializer_list<std::size_t> indices) {
    return Flags(indices);
  }

  /// Construct from mask, Do not pass your own flags here
  static Flags from_mask(StorageType mask) { return Flags(mask); }

  // Flag manipulation
  constexpr Flags& set(std::size_t flag) noexcept {
    if (flag < MaxFlags) {
      mFlags |= (StorageType(1) << flag);
    }
    return *this;
  }

  constexpr Flags& clear(std::size_t flag) noexcept {
    if (flag < MaxFlags) {
      mFlags &= ~(StorageType(1) << flag);
    }
    return *this;
  }

  constexpr Flags& toggle(std::size_t flag) noexcept {
    if (flag < MaxFlags) {
      mFlags ^= (StorageType(1) << flag);
    }
    return *this;
  }

  constexpr Flags& reset() noexcept {
    mFlags = 0;
    return *this;
  }

  /// Set flag to newState,
  /// Return ture if something changed
  constexpr bool setTo(std::size_t flag, bool newState) noexcept {
    bool oldState = test(flag);
    if (newState == oldState) {
      return false;
    }

    if (newState) {
      set(flag);
      return true;
    }

    clear(flag);
    return true;
  }

  // Query operations
  [[nodiscard]] constexpr bool test(std::size_t flag) const noexcept {
    return flag < MaxFlags && (mFlags & (StorageType(1) << flag)) != 0;
  }

  [[nodiscard]] constexpr bool any() const noexcept {
    return mFlags != StorageType(0);
  }

  [[nodiscard]] constexpr bool none() const noexcept {
    return mFlags == StorageType(0);
  }

  [[nodiscard]] constexpr bool all() const noexcept {
    return mFlags == ((StorageType(1) << MaxFlags) - 1);
  }

  // Bitwise operations
  constexpr Flags operator&(const Flags& other) const noexcept {
    return Flags(mFlags & other.mFlags);
  }

  constexpr Flags operator|(const Flags& other) const noexcept {
    return Flags(mFlags | other.mFlags);
  }

  constexpr Flags operator^(const Flags& other) const noexcept {
    return Flags(mFlags ^ other.mFlags);
  }

  constexpr Flags operator~() const noexcept {
    return Flags(~mFlags & ((StorageType(1) << MaxFlags) - 1));
  }

  constexpr Flags& operator&=(const Flags& other) noexcept {
    mFlags &= other.mFlags;
    return *this;
  }

  constexpr Flags& operator|=(const Flags& other) noexcept {
    mFlags |= other.mFlags;
    return *this;
  }

  constexpr Flags& operator^=(const Flags& other) noexcept {
    mFlags ^= other.mFlags;
    return *this;
  }

  // Comparison operators
  constexpr bool operator==(const Flags& other) const noexcept {
    return mFlags == other.mFlags;
  }

  constexpr bool operator!=(const Flags& other) const noexcept {
    return mFlags != other.mFlags;
  }

  // Access to raw value
  [[nodiscard]] constexpr StorageType raw() const noexcept { return mFlags; }

  // Convert to bool (true if any flags set)
  constexpr explicit operator bool() const noexcept { return any(); }

 private:
  /// Private because they are a bit confusing without context, they present a
  /// bit of a footgun

  /// Initialize with storage, Don't populate this with your flags, this allows
  /// creating a set from another one
  constexpr explicit Flags(StorageType initial) noexcept : mFlags(initial) {}

 private:
  StorageType mFlags;
};

}  // namespace flbool