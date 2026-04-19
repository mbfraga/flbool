// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <vector>

#include "fl_base_types.h"
#include "fl_path_source.h"

namespace flbool {


/// There is definitely a better API than this, but for now this works well enough
int boolean_op(std::vector<const IPathSource*> paths, BooleanOptions opts, IPathSink* result);


}  // namespace flbool
