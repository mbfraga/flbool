// Copyright (C) 2027 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <utility>
#include <vector>

namespace flbool::priv {

/// `radix_sort` is not worth it for less items, as it always has to go over all
/// of its counters. Use `std::sort` for those.
inline constexpr size_t kMinRadixSize = 1024;

/// Sorts by the `uint64_t` that `keyOf` returns for an item. Items with the
/// same key stay in order.
///
/// Much faster than `std::sort` for many items, where the outcome of most
/// comparisons is unpredictable. Here, nothing is compared.
template <typename T, typename KeyOf>
void radix_sort(std::vector<T> &items, KeyOf &&keyOf) {
  if (items.empty()) {
    return;
  }

  constexpr int kDigitBits = 11;
  constexpr size_t kDigits = size_t(1) << kDigitBits;  //< 2048 buckets
  constexpr size_t kPasses = 6;                        ///< Enough for 64 bits
  auto digitOf = [](uint64_t key, size_t pass) {
    return size_t(key >> (pass * kDigitBits)) & (kDigits - 1);
  };

  // How often every digit occurs, for all passes at once
  std::vector<std::array<size_t, kDigits>> counts(kPasses);
  for (const auto &item : items) {
    const uint64_t key = keyOf(item);
    for (size_t pass = 0; pass < kPasses; ++pass) {
      ++counts[pass][digitOf(key, pass)];
    }
  }

  // Sort by one digit at a time, starting with the lowest
  std::vector<T> sorted(items.size());
  for (size_t pass = 0; pass < kPasses; ++pass) {
    auto &offsets = counts[pass];
    if (offsets[digitOf(keyOf(items.front()), pass)] == items.size()) {
      continue;  // All have the same digit, like 0 if keys are small
    }
    std::exclusive_scan(offsets.begin(), offsets.end(), offsets.begin(),
                        size_t(0));
    for (const auto &item : items) {
      sorted[offsets[digitOf(keyOf(item), pass)]++] = item;
    }
    std::swap(items, sorted);
  }
}

}  // namespace flbool::priv
