// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <blend2d/blend2d.h>

#include <functional>
#include <memory>

namespace testutil {

namespace priv {
class InnerIterator;
}

class PathTraverser {
 public:
  enum class Cmd {
    e_NO_OP = 0,
    e_FIRST_MOVE_TO = 1,
    e_MOVE_TO = 2,
    e_LINE_TO = 3,
    e_QUAD_TO = 4,
    e_CUBIC_TO = 5,
    e_CLOSE = 6,
  };

  struct State {
    Cmd mCmd = Cmd::e_NO_OP;
    size_t mCmdShift = 0;
    BLPoint mP0;
    BLPoint mP1;
    BLPoint mP2;
    BLPoint mP3;
  };

  PathTraverser(const BLPathView &path);

  [[nodiscard]] bool begin(BLPoint &p0) const;

  [[nodiscard]] bool isClose() const;
  [[nodiscard]] bool isLineTo() const;
  [[nodiscard]] bool isQuadTo() const;
  [[nodiscard]] bool isCubicTo() const;

  void nextMoveTo(BLPoint &pt0) const;
  void nextLineTo(BLPoint &pt0) const;
  void nextQuadTo(BLPoint &pt0, BLPoint &pt1) const;
  void nextCubicTo(BLPoint &pt0, BLPoint &pt1, BLPoint &pt2) const;

  static void traversePath(const BLPathView &path,
                           const std::function<void(const State &)> &cbk);

 private:
  std::unique_ptr<priv::InnerIterator> mImpl;
};

}  // namespace testutil
