// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <variant>

#include "fl_bezier.h"
#include "fl_curve_base_types.h"

namespace flbool {

/// Don't really love the naming convention here. Several of the methods here
/// are a bit weird on purpose, it would be nice to clean up and improve the
/// API.

/// Hint of how a Curve may be the same
enum class CurveComp { e_DIFFERENT, e_SAME, e_REVERSED };

/// Useful to differentiate no-op from line in CurveCtrl
struct SegmentCmds {};

/// Represents the internal control points of a curve (excluding endpoints).
/// no-op       -- monostate
/// For a line  -- nothing (SegmentCmds)
/// For a quad  -- single command point
/// For a cubic -- two command points
/// PathCookie indicates a reference to a stored curve or sub-curve
struct CurveCtrl {
  using Details = std::variant<std::monostate, SegmentCmds, Bezier2::Cmds,
                               Bezier3::Cmds, PathCookie>;

  /// Helper to determine command type from variant state
  ///
  /// If other Detail options are added, this should be modified.
  [[nodiscard]] CurveCmd type() const noexcept {
    switch (m_details.index()) {
    case 0:
      return CurveCmd::NO_OP;
    case 1:
      return CurveCmd::LINE;
    case 2:
      return CurveCmd::QUAD;
    case 3:
      return CurveCmd::CUBIC;
    case 4:
      return CurveCmd::COOKIE;
    default:
      return CurveCmd::NO_OP;
    }
  }

  // clang-format off
  [[nodiscard]] bool is_noop() const noexcept { return std::holds_alternative<std::monostate>(m_details); }
  [[nodiscard]] bool is_line() const noexcept { return std::holds_alternative<SegmentCmds>(m_details); }
  [[nodiscard]] bool is_quad() const noexcept {  return std::holds_alternative<Bezier2::Cmds>(m_details); }
  [[nodiscard]] bool is_cubic() const noexcept { return std::holds_alternative<Bezier3::Cmds>(m_details);  }
  [[nodiscard]] bool is_cookie() const noexcept { return std::holds_alternative<PathCookie>(m_details);  }
  // clang-format on

  inline static CurveCtrl make_line() { return CurveCtrl{SegmentCmds{}}; }
  inline static CurveCtrl make_quad(Point c0) { return CurveCtrl{c0}; }
  inline static CurveCtrl make_cubic(Point c0, Point c1) {
    return CurveCtrl{Bezier3::Cmds{c0, c1}};
  }
  inline static CurveCtrl make_cookie(PathCookie &&cookie) {
    return CurveCtrl{std::move(cookie)};
  }

  Details m_details;
};

/// Provides unified interface for possible curve types
class Curve {
public:
  /// Possible curve data types
  using CurveData = std::variant<Bezier1, Bezier2, Bezier3>;

public:
  Curve() = default;

  template <typename T> explicit Curve(T &&c) : mC(std::forward<T>(c)) {}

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
        [&](auto &&v) -> Segment { return Segment{v.p0(), v.pn()}; }, mC);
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
        [t](auto &&v) -> std::pair<Curve, Curve> {
          auto [c1, c2] = v.split_at(t);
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

  [[nodiscard]] inline CurveComp compare(const Curve &other) const {
    // If types don't match, they aren't the same curve.
    if (mC.index() != other.mC.index()) {
      return CurveComp::e_DIFFERENT;
    }

    return std::visit(
        [&](auto &&a) -> CurveComp {
          auto &b = std::get<std::decay_t<decltype(a)>>(other.mC);

          // Check Identity
          if (epsilon_equals(a.p0(), b.p0()) &&
              epsilon_equals(a.pn(), b.pn())) {
            if constexpr (std::is_same_v<std::decay_t<decltype(a)>, Bezier1>) {
              return CurveComp::e_SAME;
            }
            if constexpr (std::is_same_v<std::decay_t<decltype(a)>, Bezier2>) {
              return epsilon_equals(a.p1(), b.p1()) ? CurveComp::e_SAME
                                                    : CurveComp::e_DIFFERENT;
            }
            if constexpr (std::is_same_v<std::decay_t<decltype(a)>, Bezier3>) {
              return (epsilon_equals(a.p1(), b.p1()) &&
                      epsilon_equals(a.p2(), b.p2()))
                         ? CurveComp::e_SAME
                         : CurveComp::e_DIFFERENT;
            }
          }

          // Check Reversed
          if (epsilon_equals(a.p0(), b.pn()) &&
              epsilon_equals(a.pn(), b.p0())) {
            auto revB = b.reversed();
            if constexpr (std::is_same_v<std::decay_t<decltype(a)>, Bezier1>)
              return CurveComp::e_REVERSED;
            if constexpr (std::is_same_v<std::decay_t<decltype(a)>, Bezier2>)
              return epsilon_equals(a.p1(), revB.p1()) ? CurveComp::e_REVERSED
                                                       : CurveComp::e_DIFFERENT;
            if constexpr (std::is_same_v<std::decay_t<decltype(a)>, Bezier3>)
              return (epsilon_equals(a.p1(), revB.p1()) &&
                      epsilon_equals(a.p2(), revB.p2()))
                         ? CurveComp::e_REVERSED
                         : CurveComp::e_DIFFERENT;
          }

          return CurveComp::e_DIFFERENT;
        },
        mC);
  }

  /// Get underlying variant--better to use one of the existing methods if
  /// possible
  [[nodiscard]] inline const CurveData &data() const { return mC; }

private:
  CurveData mC;
};

} // namespace flbool
