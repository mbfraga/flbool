// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <optional>
#include <variant>

#include "fl_assert.h"
#include "fl_bezier.h"
#include "fl_curve_base_types.h"

namespace flbool {

/// Don't really love the naming convention here. Several of the methods here
/// are a bit weird on purpose, it would be nice to clean up and improve the
/// API.

/// Variant of possible curves
using CurveData = std::variant<Bezier1, Bezier2, Bezier3>;

/// Hint of how a Curve may be the same
enum class CurveComp { e_DIFFERENT, e_SAME, e_REVERSE };

/// Variant of curve control types (excluding endpoints)
/// For a line -- monostate
/// For a quad -- single command point
/// For a cubic -- two command points
/// PathCookie indicates a reference to a stored curve or sub-curve
struct CurveCtrl {
  using Details =
      std::variant<std::monostate, Bezier2::Cmds, Bezier3::Cmds, PathCookie>;

  inline bool movable() const {
    return m_cmd == CurveCmd::QUAD || m_cmd == CurveCmd::CUBIC;
  }

  inline static CurveCtrl make_line() { return CurveCtrl{CurveCmd::LINE}; }

  inline static CurveCtrl make_quad(Point c0) {
    return CurveCtrl{CurveCmd::QUAD, c0};
  }

  inline static CurveCtrl make_cubic(Point c0, Point c1) {
    return CurveCtrl{CurveCmd::CUBIC, Bezier3::Cmds{c0, c1}};
  }

  inline static CurveCtrl make_cookie_deref(PathCookie &&cookie) {
    return CurveCtrl{CurveCmd::COOKIE, std::move(cookie)};
  }

  [[nodiscard]] inline std::optional<Point> controlPt(size_t index) const {
    return std::visit(
        [index](auto &&c) -> std::optional<Point> {
          using T = std::decay_t<decltype(c)>;
          if constexpr (std::is_same_v<T, Bezier2::Cmds>) {
            FL_ASSERT(index == 0);
            return c;
          } else if constexpr (std::is_same_v<T, Bezier3::Cmds>) {
            FL_ASSERT(index == 0 || index == 1);
            return index == 0 ? c.m_p0 : c.m_p1;
          } else {
            return std::nullopt;
          }
        },
        m_details);
  }

  /// Factory method to create a new node with updated position
  /// Does not check if point is movable--make sure you do
  CurveCtrl moved_by(size_t index, Point diff) const {
    CurveCtrl new_edge = *this;
    std::visit(
        [&diff, index](auto &&c) {
          using T = std::decay_t<decltype(c)>;
          if constexpr (std::is_same_v<T, Bezier2::Cmds>) {
            FL_ASSERT(index == 0);
            c += diff;
          } else if constexpr (std::is_same_v<T, Bezier3::Cmds>) {
            FL_ASSERT(index == 0 || index == 1);
            if (index == 0) {
              c.m_p0 += diff;
            } else {
              c.m_p1 += diff;
            }
          }
        },
        new_edge.m_details);
    return new_edge;
  }

  /// Factory method to create a new node with updated position
  /// Does not check if point is movable--make sure you do
  CurveCtrl moved_to(size_t index, Point new_pos) const {
    CurveCtrl new_edge = *this;
    std::visit(
        [&new_pos, index](auto &&c) {
          using T = std::decay_t<decltype(c)>;
          if constexpr (std::is_same_v<T, Bezier2::Cmds>) {
            FL_ASSERT(index == 0);
            c = new_pos;
          } else if constexpr (std::is_same_v<T, Bezier3::Cmds>) {
            FL_ASSERT(index == 0 || index == 1);
            if (index == 0) {
              c.m_p0 = new_pos;
            } else {
              c.m_p1 = new_pos;
            }
          }
        },
        new_edge.m_details);
    return new_edge;
  }

  CurveCmd m_cmd = CurveCmd::NO_OP;
  Details m_details;
};

/// Contains CurveData and provides a nicer API to access data and mutate a
/// curve
class Curve {
 public:
  Curve() = default;

  template <typename T>
  explicit Curve(T &&c) : mC(std::move(c)) {}

  static Curve make_line(const Point &p0, const Point &p1) {
    return Curve(Bezier1(p0, p1));
  }

  static Curve make_quad(const Point &p0, const Point &p1, const Point &p2) {
    return Curve(Bezier2(p0, p1, p2));
  }

  static Curve make_cubic(const Point &p0, const Point &p1, const Point &p2,
                          const Point &p3) {
    return Curve(Bezier3(p0, p1, p2, p3));
  }

  [[nodiscard]] inline Point p0() const {
    return std::visit([&](auto &&v) -> Point { return v.p0(); }, mC);
  }

  [[nodiscard]] inline Point pn() const {
    return std::visit([&](auto &&v) -> Point { return v.pn(); }, mC);
  }

  [[nodiscard]] inline Segment segment() const {
    return std::visit(
        [&](auto &&v) -> Segment {
          return Segment{v.p0(), v.pn()};
        },
        mC);
  }

  [[nodiscard]] inline bool pointInBoundingBox(Point pt,
                                               float tolerance) const {
    return std::visit(
        [&](auto &&v) -> bool {
          auto adj = double(tolerance);
          auto b = v.bounds().adjusted(-adj, -adj, adj, adj);
          return b.containsPoint(pt);
        },
        mC);
  }

  [[nodiscard]] inline Rect boundingBox() const {
    return std::visit([&](auto &&v) -> Rect { return v.bounds(); }, mC);
  }

  [[nodiscard]] inline CurveCtrl curveControl() const {
    return std::visit(
        [&](auto &&v) -> CurveCtrl {
          using T = std::decay_t<decltype(v)>;
          if constexpr (std::is_same_v<T, Bezier1>) {
            return CurveCtrl::make_line();
          } else if constexpr (std::is_same_v<T, Bezier2>) {
            return CurveCtrl::make_quad(v.p1());
          } else if constexpr (std::is_same_v<T, Bezier3>) {
            return CurveCtrl::make_cubic(v.p1(), v.p2());
          }
        },
        mC);
  }

  [[nodiscard]] inline Curve reversed() const {
    return std::visit([&](auto &&v) -> Curve { return Curve{v.reversed()}; },
                      mC);
  }

  [[nodiscard]] inline std::pair<Curve, Curve> split_at(double t) const {
    return std::visit(
        [&](auto &&v) -> std::pair<Curve, Curve> {
          auto [c1, c2] = v.split_at(0.5);
          return std::make_pair(Curve{c1}, Curve{c2});
        },
        mC);
  }

  [[nodiscard]] inline Curve split_between(double t0, double t1) const {
    if (t1 < t0) {
      std::swap(t1, t0);
    }
    return std::visit(
        [&](auto &&v) -> Curve { return Curve{v.split_between(t0, t1)}; }, mC);
  }

  [[nodiscard]] inline CurveComp isSameOrReverse(const Curve &other) const {
    if (auto segA = std::get_if<Bezier1>(&mC)) {
      auto segB = std::get_if<Bezier1>(&other.mC);
      if (!segB) {
        return CurveComp::e_DIFFERENT;
      }
      if (epsilon_equals(segA->p0(), segB->p0())) {
        return epsilon_equals(segA->pn(), segB->pn()) ? CurveComp::e_SAME
                                                      : CurveComp::e_DIFFERENT;
      } else if (epsilon_equals(segA->p0(), segB->pn())) {
        return epsilon_equals(segA->pn(), segB->p0()) ? CurveComp::e_REVERSE
                                                      : CurveComp::e_DIFFERENT;
      }
    } else if (auto segA = std::get_if<Bezier2>(&mC)) {
      auto segB = std::get_if<Bezier2>(&other.mC);
      if (!segB) {
        return CurveComp::e_DIFFERENT;
      }
      if (epsilon_equals(segA->p0(), segB->p0())) {
        if (epsilon_equals(segA->pn(), segB->pn())) {
          return epsilon_equals(segA->p1(), segB->p1())
                     ? CurveComp::e_SAME
                     : CurveComp::e_DIFFERENT;
        }
      } else if (epsilon_equals(segA->p0(), segB->pn())) {
        if (epsilon_equals(segA->pn(), segB->p0())) {
          auto rev = segB->reversed();
          return epsilon_equals(segA->p1(), rev.p1()) ? CurveComp::e_REVERSE
                                                      : CurveComp::e_DIFFERENT;
        }
      }
    } else if (auto segA = std::get_if<Bezier3>(&mC)) {
      auto segB = std::get_if<Bezier3>(&other.mC);
      if (!segB) {
        return CurveComp::e_DIFFERENT;
      }

      if (epsilon_equals(segA->p0(), segB->p0())) {
        if (epsilon_equals(segA->pn(), segB->pn())) {
          if (epsilon_equals(segA->p1(), segB->p1()) &&
              epsilon_equals(segA->p2(), segB->p2())) {
            return CurveComp::e_SAME;
          }

          if (epsilon_equals(segA->p0(), segA->pn())) {
            // If loops, then reverse may match
            auto rev = segB->reversed();
            return epsilon_equals(segA->p1(), rev.p1()) &&
                           epsilon_equals(segA->p2(), rev.p2())
                       ? CurveComp::e_REVERSE
                       : CurveComp::e_DIFFERENT;
          }
        }
      } else if (epsilon_equals(segA->p0(), segB->pn())) {
        if (epsilon_equals(segA->pn(), segB->p0())) {
          auto rev = segB->reversed();
          return epsilon_equals(segA->p1(), rev.p1()) &&
                         epsilon_equals(segA->p2(), rev.p2())
                     ? CurveComp::e_REVERSE
                     : CurveComp::e_DIFFERENT;
        }
      }
    }
    return CurveComp::e_DIFFERENT;
  }

  /// Get underlying variant--better to use one of the existing methods if
  /// possible
  [[nodiscard]] inline const CurveData &data() const { return mC; }

 private:
  CurveData mC;
};

}  // namespace flbool
