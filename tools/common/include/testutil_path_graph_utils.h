// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the MIT license.
//
// Author: Martin B. Fraga

#pragma once

#include <blend2d/blend2d.h>

namespace flbool {
struct RawGraph;
class PathGraph;
} // namespace flbool

namespace testutil {

namespace PathGraphUtils {

int add_path_to_graph(const BLPath &path, flbool::RawGraph &outGraph);

BLPath graph_to_path(const flbool::PathGraph &graph);

} // namespace PathGraphUtils

} // namespace testutil
