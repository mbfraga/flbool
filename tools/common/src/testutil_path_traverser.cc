// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "testutil_path_traverser.h"

namespace testutil {

namespace priv {

class InnerIterator {
 private:
  struct PITransform {
    inline PITransform() noexcept {}
    inline void apply(BLPoint &dst, const BLPoint &src) noexcept { dst = src; }
  };

 public:
  InnerIterator(const BLPathView &path) noexcept
      : mTransform(PITransform()),
        mVtxPtr(nullptr),
        mCmdPtr(nullptr),
        mCmdEnd(nullptr),
        mCmdEndMinus2(nullptr) {
    reset(path.vertex_data, path.command_data, path.size);
  }

  inline void reset(const BLPoint *vtxData,
                    const uint8_t *cmdData,
                    size_t count) noexcept {
    mVtxPtr = vtxData;
    mCmdPtr = cmdData;
    mCmdEnd = cmdData + count;
    mCmdEndMinus2 = mCmdEnd - 2;
    mCmdIndex = 0;
  }

  inline void reset(const BLPathView &path) noexcept {
    reset(path.vertex_data, path.command_data, path.size);
  }

  inline bool begin(BLPoint &initial) noexcept {
    for (;;) {
      if (mCmdPtr == mCmdEnd)
        return false;

      uint32_t cmd = mCmdPtr[0];
      mCmdPtr++;
      mVtxPtr++;
      mCmdIndex++;

      if (cmd != BL_PATH_CMD_MOVE)
        continue;

      mTransform.apply(initial, mVtxPtr[-1]);
      return true;
    }
  }

  inline void beforeNextBegin() noexcept {}

  inline bool isClose() const noexcept {
    return mCmdPtr != mCmdEnd && mCmdPtr[0] == BL_PATH_CMD_CLOSE;
  }
  inline bool isLineTo() const noexcept {
    return mCmdPtr != mCmdEnd && mCmdPtr[0] == BL_PATH_CMD_ON;
  }
  inline bool isQuadTo() const noexcept {
    return mCmdPtr <= mCmdEndMinus2 && mCmdPtr[0] == BL_PATH_CMD_QUAD;
  }
  inline bool isCubicTo() const noexcept {
    return mCmdPtr < mCmdEndMinus2 && mCmdPtr[0] == BL_PATH_CMD_CUBIC;
  }

  inline size_t currentShift() const noexcept { return mCmdIndex; }

  inline void nextMoveTo(BLPoint &pt1) noexcept {
    mTransform.apply(pt1, mVtxPtr[0]);
    mCmdPtr++;
    mVtxPtr++;
    mCmdIndex++;
  }

  inline void nextLineTo(BLPoint &pt1) noexcept { nextMoveTo(pt1); }

  inline void nextQuadTo(BLPoint &pt1, BLPoint &pt2) noexcept {
    mTransform.apply(pt1, mVtxPtr[0]);
    mTransform.apply(pt2, mVtxPtr[1]);
    mCmdPtr += 2;
    mVtxPtr += 2;
    mCmdIndex += 2;
  }

  inline void nextCubicTo(BLPoint &pt1, BLPoint &pt2, BLPoint &pt3) noexcept {
    mTransform.apply(pt1, mVtxPtr[0]);
    mTransform.apply(pt2, mVtxPtr[1]);
    mTransform.apply(pt3, mVtxPtr[2]);
    mCmdPtr += 3;
    mVtxPtr += 3;
    mCmdIndex += 3;
  }

 private:
  PITransform mTransform;

  const BLPoint *mVtxPtr;
  const uint8_t *mCmdPtr;
  const uint8_t *mCmdEnd;
  const uint8_t *mCmdEndMinus2;
  size_t mCmdIndex = 0;
};

}  // namespace priv

PathTraverser::PathTraverser(const BLPathView &path)
    : mImpl(std::make_unique<priv::InnerIterator>(path)) {}

bool PathTraverser::begin(BLPoint &p0) const {
  return mImpl->begin(p0);
}

bool PathTraverser::isClose() const {
  return mImpl->isClose();
}

bool PathTraverser::isLineTo() const {
  return mImpl->isLineTo();
}

bool PathTraverser::isQuadTo() const {
  return mImpl->isLineTo();
}

bool PathTraverser::isCubicTo() const {
  return mImpl->isCubicTo();
}

void PathTraverser::nextMoveTo(BLPoint &pt0) const {
  mImpl->nextMoveTo(pt0);
}

void PathTraverser::nextLineTo(BLPoint &pt0) const {
  mImpl->nextLineTo(pt0);
}

void PathTraverser::nextQuadTo(BLPoint &pt0, BLPoint &pt1) const {
  mImpl->nextQuadTo(pt0, pt1);
}

void PathTraverser::nextCubicTo(BLPoint &pt0,
                                BLPoint &pt1,
                                BLPoint &pt2) const {
  mImpl->nextCubicTo(pt0, pt1, pt2);
}

void PathTraverser::traversePath(
    const BLPathView &path,
    const std::function<void(const State &)> &cbk) {
  if (!cbk) {
    return;
  }

  State mState;
  auto traverser = PathTraverser(path);
  bool firstMoveTo = true;

  while (traverser.begin(mState.mP0)) {
    BLPoint pathStart(mState.mP0);
    BLPoint lastPoint = pathStart;
    mState.mCmd = firstMoveTo ? Cmd::e_FIRST_MOVE_TO : Cmd::e_MOVE_TO;
    mState.mCmdShift = traverser.mImpl->currentShift() - 1;
    cbk(mState);

    for (;;) {
      mState.mP0 = lastPoint;
      if (traverser.isLineTo()) {
        traverser.nextLineTo(mState.mP1);
        lastPoint = mState.mP1;
        mState.mCmd = Cmd::e_LINE_TO;
      } else if (traverser.isQuadTo()) {
        traverser.nextQuadTo(mState.mP1, mState.mP2);
        lastPoint = mState.mP2;
        mState.mCmd = Cmd::e_QUAD_TO;
      } else if (traverser.isCubicTo()) {
        traverser.nextCubicTo(mState.mP1, mState.mP2, mState.mP3);
        lastPoint = mState.mP3;
        mState.mCmd = Cmd::e_CUBIC_TO;
      } else {
        mState.mP1 = pathStart;
        lastPoint = mState.mP1;
        if (traverser.isClose()) {
          mState.mCmd = Cmd::e_CLOSE;
          mState.mCmdShift = traverser.mImpl->currentShift() - 1;
          cbk(mState);
        }
        break;
      }

      mState.mCmdShift = traverser.mImpl->currentShift() - 1;
      cbk(mState);
    }

    mState.mCmd = Cmd::e_NO_OP;
  }
}

}  // namespace testutil
