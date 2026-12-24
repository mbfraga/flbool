// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <cstdint>
#include <initializer_list>

namespace flbool {

/// Gemini-generated
/// 8-bit storage flag wrapper.
/// Fully constexpr in C++11 and later.
class Flags {
public:
  using StorageType = std::uint8_t;
  static constexpr std::size_t MaxFlags = 8;

  constexpr Flags() noexcept : mFlags(0) {}

  /// Constructs Flags from a list of indices: Flags{0, 2, 3}
  constexpr Flags(std::initializer_list<std::size_t> indices) noexcept
      : mFlags(0) {
    for (auto idx : indices) {
      if (idx < MaxFlags) {
        mFlags |= (StorageType(1) << idx);
      }
    }
  }

  // Static Factories
  static constexpr Flags fromIndex(std::size_t i) {
    return Flags(i < MaxFlags ? (StorageType(1) << i) : 0);
  }
  static constexpr Flags fromMask(StorageType mask) { return Flags(mask); }

  // --- Flag Manipulation ---

  constexpr Flags &set(std::size_t idx) noexcept {
    if (idx < MaxFlags) {
      mFlags |= (StorageType(1) << idx);
    }
    return *this;
  }

  constexpr Flags &clear(std::size_t idx) noexcept {
    if (idx < MaxFlags) {
      mFlags &= ~(StorageType(1) << idx);
    }
    return *this;
  }

  constexpr Flags &toggle(std::size_t idx) noexcept {
    if (idx < MaxFlags) {
      mFlags ^= (StorageType(1) << idx);
    }
    return *this;
  }

  constexpr Flags &reset() noexcept {
    mFlags = 0;
    return *this;
  }

  /// Sets flag to newState. Returns true if the value changed.
  constexpr bool setTo(std::size_t idx, bool newState) noexcept {
    if (idx >= MaxFlags) {
      return false;
    }
    bool oldState = test(idx);
    if (oldState == newState) {
      return false;
    }
    newState ? set(idx) : clear(idx);
    return true;
  }

  // --- Query Operations ---

  [[nodiscard]] constexpr bool test(std::size_t idx) const noexcept {
    return idx < MaxFlags && (mFlags & (StorageType(1) << idx));
  }

  [[nodiscard]] constexpr bool any() const noexcept { return mFlags != 0; }
  [[nodiscard]] constexpr bool none() const noexcept { return mFlags == 0; }
  [[nodiscard]] constexpr bool all() const noexcept {
    return mFlags == static_cast<StorageType>((1u << MaxFlags) - 1);
  }

  // --- Bitwise Operators ---

  constexpr Flags operator~() const noexcept {
    return Flags(static_cast<StorageType>(~mFlags & ((1u << MaxFlags) - 1)));
  }

  constexpr Flags &operator|=(const Flags &o) noexcept {
    mFlags |= o.mFlags;
    return *this;
  }
  constexpr Flags &operator&=(const Flags &o) noexcept {
    mFlags &= o.mFlags;
    return *this;
  }
  constexpr Flags &operator^=(const Flags &o) noexcept {
    mFlags ^= o.mFlags;
    return *this;
  }

  friend constexpr Flags operator|(Flags a, const Flags &b) noexcept {
    return a |= b;
  }
  friend constexpr Flags operator&(Flags a, const Flags &b) noexcept {
    return a &= b;
  }
  friend constexpr Flags operator^(Flags a, const Flags &b) noexcept {
    return a ^= b;
  }

  // --- Comparison & Utility ---

  constexpr bool operator==(const Flags &o) const noexcept {
    return mFlags == o.mFlags;
  }
  constexpr bool operator!=(const Flags &o) const noexcept {
    return mFlags != o.mFlags;
  }

  [[nodiscard]] constexpr StorageType raw() const noexcept { return mFlags; }
  constexpr explicit operator bool() const noexcept { return any(); }

private:
  // Private constructor for internal use
  constexpr explicit Flags(StorageType initial) noexcept : mFlags(initial) {}
  StorageType mFlags;
};
} // namespace flbool
