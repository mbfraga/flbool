// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <blend2d/blend2d.h>
#include <string>

namespace testutil {

std::string path_to_svg(const BLPath &path);

BLPath svg_to_path(const std::string &path);

}  // namespace testutil
