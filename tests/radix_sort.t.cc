// Copyright (C) 2027 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "fl_radix_sort.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

using namespace flbool;

namespace {

struct Item {
  uint64_t key;
  size_t index;

  bool operator==(const Item &) const = default;
};

/// Compares with `std::stable_sort`, for random keys with only the bits of
/// `mask`
void check(size_t count, uint64_t mask) {
  CAPTURE(count);
  CAPTURE(mask);
  std::mt19937_64 rng(1);
  std::vector<Item> items;
  for (size_t i = 0; i < count; ++i) {
    items.push_back({rng() & mask, i});
  }
  auto expected = items;
  std::ranges::stable_sort(expected, {}, &Item::key);
  priv::radix_sort(items, [](const Item &item) { return item.key; });
  CHECK(items == expected);
}

}  // namespace

TEST_CASE("[radix_sort] sorts keys of any size") {
  for (const int bits : {1, 10, 11, 12, 22, 23, 63, 64}) {
    for (const size_t count : {0, 1, 2, 3000}) {
      check(count, ~uint64_t(0) >> (64 - bits));
    }
  }
}

TEST_CASE("[radix_sort] keeps the order of items with the same key") {
  check(3000, 0);
  check(3000, 0b111);
}

TEST_CASE("[radix_sort] skips digits that are all the same") {
  check(3000, uint64_t(0x7ff) << 22);
  check(3000, uint64_t(1) << 63 | 1);
}
