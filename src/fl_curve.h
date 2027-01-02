// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <type_traits>
#include <utility>
#include <variant>

#include "fl_assert.h"
#include "fl_bezier.h"
#include "fl_conic.h"
#include "fl_math.h"

namespace flbool {

/// Don't really love the naming convention here. Several of the methods here
/// are a bit weird on purpose, it would be nice to clean up and improve the
/// API.

/// Hint of how a Curve may be the same
enum class CurveComp { e_DIFFERENT, e_SAME, e_REVERSED };

/// A line has no control points
struct SegmentCmds {};

/// Represents the internal control points of a curve (excluding endpoints).
/// For a line  -- nothing (SegmentCmds)
/// For a quad  -- single control point
/// For a cubic -- two control points
/// For a conic -- single control point, and weights
struct CurveCtrl {
  using Details =
      std::variant<SegmentCmds, Bezier2::Cmds, Bezier3::Cmds, Conic::Cmds>;

  inline static CurveCtrl make_line() { return CurveCtrl{SegmentCmds{}}; }
  inline static CurveCtrl make_quad(Point c0) { return CurveCtrl{c0}; }
  inline static CurveCtrl make_cubic(Point c0, Point c1) {
    return CurveCtrl{Bezier3::Cmds{c0, c1}};
  }
  inline static CurveCtrl make_conic(Point c0, double w1, double w2) {
    return CurveCtrl{Conic::Cmds{c0, w1, w2}};
  }

  Details m_details;
};

/// Provides unified interface for possible curve types
class Curve {
 public:
  /// Possible curve data types
  using CurveData = std::variant<Bezier1, Bezier2, Bezier3, Conic>;

 public:
  Curve() = default;

  explicit Curve(CurveData c) : mC(std::move(c)) {}

  static Curve make_line(const Point &p0, const Point &p1) {
    return Curve(Bezier1(p0, p1));
  }
  static Curve make_quad(const Point &p0, const Point &p1, const Point &p2) {
    return Curve(Bezier2(p0, p1, p2));
  }
  static Curve make_cubic(const Point &p0,
                          const Point &p1,
                          const Point &p2,
                          const Point &p3) {
    return Curve(Bezier3(p0, p1, p2, p3));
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
          } else if constexpr (std::is_same_v<T, Conic>) {
            return CurveCtrl::make_conic(v.p1(), v.m_w1, v.m_w2);
          }
        },
        mC);
  }

  [[nodiscard]] inline Curve reversed() const {
    return std::visit([&](auto &&v) -> Curve { return Curve{v.reversed()}; },
                      mC);
  }

  /// Part of the curve between two times. Always goes forward, the times are
  /// swapped if t1 < t0.
  [[nodiscard]] inline Curve split_between(double t0, double t1) const {
    if (t1 < t0) {
      std::swap(t1, t0);
    }
    return std::visit(
        [&](auto &&v) -> Curve { return Curve{v.split_between(t0, t1)}; }, mC);
  }

  /// The same curve as a cubic, with the same times. Not possible for conics.
  [[nodiscard]] inline Bezier3 to_cubic() const {
    return std::visit(
        [](const auto &v) -> Bezier3 {
          using T = std::decay_t<decltype(v)>;
          if constexpr (std::is_same_v<T, Bezier1>) {
            return {v.p0(), v.valueAt(1.0 / 3.0), v.valueAt(2.0 / 3.0), v.pn()};
          } else if constexpr (std::is_same_v<T, Bezier2>) {
            return {v.p0(), lerp(v.p0(), v.p1(), 2.0 / 3.0),
                    lerp(v.pn(), v.p1(), 2.0 / 3.0), v.pn()};
          } else if constexpr (std::is_same_v<T, Bezier3>) {
            return v;
          } else {
            FL_ASSERT(false);
            return {v.p0(), v.p1(), v.p1(), v.pn()};
          }
        },
        mC);
  }

  /// The same curve with the same times, for code that handles all curves
  /// alike: only conics can not be converted to a cubic.
  [[nodiscard]] inline std::variant<Bezier3, Conic> to_cubic_or_conic() const {
    if (const auto *conic = std::get_if<Conic>(&mC)) {
      return *conic;
    }
    return to_cubic();
  }

  [[nodiscard]] inline Rect bounds() const {
    return std::visit([](const auto &v) { return v.bounds(); }, mC);
  }

  /// Compares control points within `epsilon` units, and weights. A curve that
  /// equals its own reverse is e_SAME.
  [[nodiscard]] inline CurveComp compare(const Curve &other,
                                         double epsilon = FL_EPSILON) const {
    // If types don't match, they aren't the same curve.
    if (mC.index() != other.mC.index()) {
      return CurveComp::e_DIFFERENT;
    }

    return std::visit(
        [&](const auto &a) -> CurveComp {
          using T = std::decay_t<decltype(a)>;
          const auto &b = std::get<T>(other.mC);

          if (control_points_equal(a, b, epsilon)) {
            return CurveComp::e_SAME;
          }
          // Closed curves have the same endpoints both ways, so this has to be
          // checked even if the endpoints matched above.
          if (control_points_equal(a, b.reversed(), epsilon)) {
            return CurveComp::e_REVERSED;
          }
          return CurveComp::e_DIFFERENT;
        },
        mC);
  }

  /// Get underlying variant--better to use one of the existing methods if
  /// possible
  [[nodiscard]] inline const CurveData &data() const { return mC; }

 private:
  template <typename T>
  [[nodiscard]] static bool control_points_equal(const T &a,
                                                 const T &b,
                                                 double epsilon) {
    if (!epsilon_equals(a.p0(), b.p0(), epsilon) ||
        !epsilon_equals(a.pn(), b.pn(), epsilon)) {
      return false;
    }
    if constexpr (std::is_same_v<T, Bezier2>) {
      return epsilon_equals(a.p1(), b.p1(), epsilon);
    } else if constexpr (std::is_same_v<T, Bezier3>) {
      return epsilon_equals(a.p1(), b.p1(), epsilon) &&
             epsilon_equals(a.p2(), b.p2(), epsilon);
    } else if constexpr (std::is_same_v<T, Conic>) {
      // Weights have no unit, so `epsilon` does not apply to them
      return epsilon_equals(a.p1(), b.p1(), epsilon) &&
             epsilon_equals(a.m_w1, b.m_w1) && epsilon_equals(a.m_w2, b.m_w2);
    } else {
      return true;
    }
  }

  CurveData mC;
};

}  // namespace flbool
