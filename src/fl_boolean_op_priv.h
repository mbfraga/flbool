// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include "../include/flbool/fl_base_types.h"

namespace flbool {

struct RawGraph;

RawGraph boolean_op(const RawGraph &a, const RawGraph &b,
                    const BooleanOptions &opts);

} // namespace flbool
