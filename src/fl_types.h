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

  /// Special failure cases
  FL_MISS = -2,
};

/// Returned by a visitor callback to tell the visit whether to go on.
enum VisitRes {
  e_FL_CONTINUE = 0,    ///< Go on to the next item
  e_FL_KILL_VISIT = 1,  ///< Stop, no further items are visited
};

}  // namespace flbool
