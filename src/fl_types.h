// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <stdint.h>

/// Collection of very generic, simple types used mostly to keep code
/// readable and self-documenting
namespace flbool {

/// Simple error enum with an error code.
/// In the future, this could be turned into a more interesting
/// error API if needed.
enum Error : int32_t {
  FL_SUCCESS = 0,
  FL_ERROR = -1,

  /// Special failure cases
  FL_MISS = -2,

  /// Special succes cases
  FL_NOOP = 10,
};


/// Result of Visit step, tells visit handler what should happen next in a visit
/// algorithm.
///
/// - Continue will continue the visit as normal
/// - End will consider current branch a dead-end. Siblings will be visited.
/// - Kill vist entirely, not further relations should be visited at all.
enum VisitRes {
  e_FL_CONTINUE = 0,    ///< Continue recursion
  e_FL_END_BRANCH = 1,  ///< End recursion. Children will not be visited
  e_FL_KILL_VISIT = 2,  ///< Kill visit entirely
};


}