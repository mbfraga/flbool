// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <blend2d/blend2d.h>

namespace flbool {
struct RawGraph;
class PathGraph;
}  // namespace flbool

namespace testutil {

namespace PathGraphUtils {

int add_path_to_graph(const BLPath &path, flbool::RawGraph &outGraph);

BLPath graph_to_path(const flbool::PathGraph &graph);

flbool::RawGraph graph_from_circle(BLCircle circle, bool rev = false);
flbool::RawGraph graph_from_rect(BLRect rect, bool rev = false);

}  // namespace PathGraphUtils

}  // namespace testutil
