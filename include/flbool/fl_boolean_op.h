// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <vector>

#include "fl_base_types.h"

// struct Path;
// struct PathGraph;
// struct RawGraph;

namespace flbool {

/// This is a public API -- need to figure out how to expose these things

// RawGraph booleanOp(const std::vector<Path>& paths, const BooleanOptions&
// opts);
// TODO
/*
  FL_PROFILE_ZONE;
  if (paths.empty()) {
    return {};
  }

  if (paths.size() == 1) {
    return flgm::PathGraph::baseGraphFromBasePath(paths.front());
  }

  auto it = paths.begin();
  const BLPath *pathA = nullptr;
  while (it != paths.end()) {
    if (!it->is_empty()) {
      pathA = &(*it);
      ++it;
      break;
    }
    ++it;
  }

  auto current = pathA ? flgm::PathGraph::rawGraphFromBasePath(*pathA)
                       : flgm::PG2::RawGraph{};

  // TODO I wonder if some ops can be more efficient than this

  while (it != paths.end()) {
    if (it->is_empty()) {
      it++;
      continue;
    }

    auto tmpB = flgm::PathGraph::rawGraphFromBasePath(*it);
    current = booleanOpToPathGraph4(current, tmpB, opts, simplifyTolerance,
                                    flattenTolerance, snapRoundTolerance,
                                    stitchContiguous);
    it++;
  }

  return PathGraph(PG2::Graph(std::move(current)));
  */
}  // namespace flbool
