// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <cstdint>

/// Collection of very generic, simple types used mostly to keep code
/// readable and self-documenting
namespace flbool {

/// Simple error enum with an error code.
/// In the future, this could be turned into a more interesting
/// error API if needed.
enum Error : std::int32_t {
  FL_SUCCESS = 0,
  FL_ERROR = -1,
};

}  // namespace flbool
