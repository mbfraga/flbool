// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga
//
// This code is copied/adapted from Blend2D <https://blend2d.com> and therefore
// it is partly or wholly licensed under Zlib
// See THIRD_PARTY_LICENSES

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <tuple>
#include <utility>

#include "fl_assert.h"
#include "fl_math.h"

// Based off blend2d

namespace flbool {

// TODO -- should provide the ability to just use Blend2D if available

struct Point {
  inline constexpr Point() noexcept : x{0.0}, y{0.0} {}
  inline constexpr Point(double nx, double ny) noexcept : x{nx}, y{ny} {}
  inline Point &operator=(const Point &other) noexcept = default;

  inline void reset() noexcept { reset(0, 0); }
  inline void reset(const Point &other) noexcept { reset(other.x, other.y); }
  inline void reset(double x_value, double y_value) noexcept {
    x = x_value;
    y = y_value;
  }

  double x;
  double y;
};

struct PointI {
  inline constexpr PointI() noexcept : x{0}, y{0} {}
  inline constexpr PointI(int64_t nx, int64_t ny) noexcept : x{nx}, y{ny} {}
  inline PointI &operator=(const PointI &other) noexcept = default;

  [[nodiscard]] bool operator==(const PointI &other) const noexcept {
    return x == other.x && y == other.y;
  }

  [[nodiscard]] bool operator!=(const PointI &other) const noexcept {
    return !operator==(other);
  }

  inline void reset() noexcept { reset(0, 0); }
  inline void reset(const PointI &other) noexcept { reset(other.x, other.y); }
  inline void reset(int64_t x_value, int64_t y_value) noexcept {
    x = x_value;
    y = y_value;
  }

  int64_t x;
  int64_t y;
};

struct Rect {
  inline Rect() noexcept = default;
  inline constexpr Rect(double x0, double y0, double x1, double y1)
      : x{x0}, y{y0}, w{x1 - x0}, h{y1 - y0} {}

  [[nodiscard]] inline bool empty() const noexcept {
    return width() <= 0 || height() <= 0;
  }

  [[nodiscard]] inline static Rect make_from_corners(Point p0, Point p1) {
    if (p0.x > p1.x) {
      std::swap(p0.x, p1.x);
    }
    if (p0.y > p1.y) {
      std::swap(p0.y, p1.y);
    }
    return Rect(p0.x, p0.y, p1.x, p1.y);
  }

  /// Returns Rect with adjusted values via + operator on each correspondingly
  [[nodiscard]] inline Rect adjusted(double left,
                                     double top,
                                     double right,
                                     double bottom) const noexcept {
    return Rect(this->left() + left, this->top() + top, this->right() + right,
                this->bottom() + bottom);
  }

  /// Modifies this to enclose pt with minimal adjustment
  inline void enclose(const Point &pt) noexcept {
    if (x > pt.x) {
      w += x - pt.x;
      x = pt.x;
    } else if (right() < pt.x) {
      w += pt.x - right();
    }

    if (y > pt.y) {
      h += y - pt.y;
      y = pt.y;
    } else if (bottom() < pt.y) {
      h += pt.y - bottom();
    }
  }

  [[nodiscard]] inline constexpr Point top_left() const {
    return {left(), top()};
  }
  [[nodiscard]] inline constexpr Point bottom_right() const {
    return {right(), bottom()};
  }

  [[nodiscard]] inline constexpr double top() const { return y; }
  [[nodiscard]] inline constexpr double left() const { return x; }
  [[nodiscard]] inline constexpr double bottom() const { return y + h; }
  [[nodiscard]] inline constexpr double right() const { return x + w; }

  [[nodiscard]] inline constexpr double width() const { return w; }
  [[nodiscard]] inline constexpr double height() const { return h; }

  /// Returns true if `p` is inside, or on the border
  [[nodiscard]] inline constexpr bool contains(const Point &p) const noexcept {
    return p.x >= left() && p.x <= right() && p.y >= top() && p.y <= bottom();
  }

  /// Returns true if this intersects with other, perfect adjacency returns
  /// false. Also false if either is flat (no width or height), so pad the
  /// bounds of anything that may be a horizontal or vertical line.
  [[nodiscard]] inline bool intersects(const Rect &other) const noexcept {
    if (empty() || other.empty()) {
      return false;
    }

    return (left() < other.right() && right() > other.left() &&
            top() < other.bottom() && bottom() > other.top());
  }

  double x = 0.0;
  double y = 0.0;
  double w = 0.0;
  double h = 0.0;
};

// clang-format off
static inline constexpr Point operator-(const Point& a) noexcept { return Point(-a.x, -a.y); }

static inline constexpr Point operator+(const Point& a, double b) noexcept { return Point(a.x + b, a.y + b); }
static inline constexpr Point operator-(const Point& a, double b) noexcept { return Point(a.x - b, a.y - b); }
static inline constexpr Point operator*(const Point& a, double b) noexcept { return Point(a.x * b, a.y * b); }
static inline constexpr Point operator/(const Point& a, double b) noexcept { return Point(a.x / b, a.y / b); }

static inline constexpr Point operator+(double a, const Point& b) noexcept { return Point(a + b.x, a + b.y); }
static inline constexpr Point operator-(double a, const Point& b) noexcept { return Point(a - b.x, a - b.y); }
static inline constexpr Point operator*(double a, const Point& b) noexcept { return Point(a * b.x, a * b.y); }
static inline constexpr Point operator/(double a, const Point& b) noexcept { return Point(a / b.x, a / b.y); }

static inline constexpr Point operator+(const Point& a, const Point& b) noexcept { return Point(a.x + b.x, a.y + b.y); }
static inline constexpr Point operator-(const Point& a, const Point& b) noexcept { return Point(a.x - b.x, a.y - b.y); }
static inline constexpr Point operator*(const Point& a, const Point& b) noexcept { return Point(a.x * b.x, a.y * b.y); }
static inline constexpr Point operator/(const Point& a, const Point& b) noexcept { return Point(a.x / b.x, a.y / b.y); }

static inline Point& operator+=(Point& a, double b) noexcept { a.reset(a.x + b, a.y + b); return a; }
static inline Point& operator-=(Point& a, double b) noexcept { a.reset(a.x - b, a.y - b); return a; }
static inline Point& operator*=(Point& a, double b) noexcept { a.reset(a.x * b, a.y * b); return a; }
static inline Point& operator/=(Point& a, double b) noexcept { a.reset(a.x / b, a.y / b); return a; }

static inline Point& operator+=(Point& a, const Point& b) noexcept { a.reset(a.x + b.x, a.y + b.y); return a; }
static inline Point& operator-=(Point& a, const Point& b) noexcept { a.reset(a.x - b.x, a.y - b.y); return a; }
static inline Point& operator*=(Point& a, const Point& b) noexcept { a.reset(a.x * b.x, a.y * b.y); return a; }
static inline Point& operator/=(Point& a, const Point& b) noexcept { a.reset(a.x / b.x, a.y / b.y); return a; }
// clang-format on

/// Compares points exactly. Note that 0.0 and -0.0 are equal, rounding may give
/// either.
[[nodiscard]] static inline bool equals(const Point &a,
                                        const Point &b) noexcept {
  return a.x == b.x && a.y == b.y;
}

/// Use this to compare points known to have been rounded to nearest integer
/// Epsilon equality
[[nodiscard]] inline bool epsilon_equals(const Point &a,
                                         const Point &b,
                                         double eps = FL_EPSILON) {
  return epsilon_equals(a.x, b.x, eps) && epsilon_equals(a.y, b.y, eps);
}

/// Offset of the snap rounding pixels, so that pixel (x, y) is centered on
/// (x - kPixelShift.x, y - kPixelShift.y).
///
/// Edges between points on the grid often pass exactly through the corner of
/// four pixels. Without the offset they would touch all four, in no particular
/// order. The components differ so that diagonals do not hit the corners
/// either.
inline constexpr struct {
  double x = 1e-6;
  double y = 0.618e-6;
} kPixelShift;

/// Max distance, per axis, between a point and the pixel it rounds to
inline constexpr double kPixelReach = 0.5 + 1e-6;

/// The same as `std::floor`, but only for numbers that fit in 64 bits. Pixels
/// always do, see `max_coordinate`.
[[nodiscard]] inline double floor_to_pixel(double v) {
#if defined(__x86_64__) && !defined(__SSE4_1__)
  // Here `std::floor` is a function call, and not a single instruction
  const auto whole = double(int64_t(v));
  return whole - double(whole > v);
#else
  return std::floor(v);
#endif
}

/// Rounds to the snap rounding pixel that contains the point
[[nodiscard]] inline Point round(const Point &a) {
  return {floor_to_pixel(a.x + 0.5 + kPixelShift.x),
          floor_to_pixel(a.y + 0.5 + kPixelShift.y)};
}

/// Performs lerp on each dimension between points
///
/// Much faster than `std::lerp`, which also handles infinity and overflows. The
/// result is exactly `p1` at 0 and `p2` at 1.
[[nodiscard]] inline Point lerp(const Point &p1, const Point &p2, double t) {
  // The line below can miss `p2` by a rounding error. The end of a curve could
  // then round to another pixel than the start of the next one.
  if (t == 1.0) {
    return p2;
  }
  return Point(p1.x + t * (p2.x - p1.x), p1.y + t * (p2.y - p1.y));
}

[[nodiscard]] inline double cross_product(Point p1, Point p2) {
  return p1.x * p2.y - p1.y * p2.x;
}

[[nodiscard]] inline double dot_product(Point p1, Point p2) {
  return p1.x * p2.x + p1.y * p2.y;
}

/// Returns the squared length of a point treated as a vector
[[nodiscard]] inline double length_squared(double x, double y) {
  return x * x + y * y;
}

/// Returns the squared length of a point treated as a vector
[[nodiscard]] inline double length_squared(Point p) {
  return length_squared(p.x, p.y);
}

/// Returns the squared length between points
[[nodiscard]] inline double length_squared_between_points(double x0,
                                                          double y0,
                                                          double x1,
                                                          double y1) {
  return length_squared(x0 - x1, y0 - y1);
}

/// Returns the squared length between points
[[nodiscard]] inline double length_squared_between_points(Point p0, Point p1) {
  return length_squared_between_points(p0.x, p0.y, p1.x, p1.y);
}

/// Returns the squared distance between a point and the closest one on a
/// segment
[[nodiscard]] inline double distance_squared_to_segment(Point p,
                                                        Point p0,
                                                        Point p1) {
  const auto v = p1 - p0;
  const double lengthSq = length_squared(v);
  const double t = lengthSq > 0 ? dot_product(p - p0, v) / lengthSq : 0.0;
  return length_squared_between_points(p,
                                       lerp(p0, p1, std::clamp(t, 0.0, 1.0)));
}

/// Returns reflection of a point across a mirror point.
[[nodiscard]] inline Point reflect(Point mirrorPoint, Point pointToReflect) {
  return 2 * mirrorPoint - pointToReflect;
}

/// Returns twice the signed area of a triangle
[[nodiscard]] inline double signed_area(Point p0, Point p1, Point p) {
  // `result < 0` -> `p` is below `(p0, p1)`
  // `result > 0` -> `p` is above `(p0, p1)`
  const auto v1 = p1 - p0;
  const auto v2 = p - p0;
  return cross_product(v1, v2);
}

/// Returns true if p0 is lexicographically less than p1. Points must be finite.
[[nodiscard]] inline bool lexicographically_less(Point p0, Point p1) {
  FL_ASSERT(std::isfinite(p0.x) && std::isfinite(p0.y));
  FL_ASSERT(std::isfinite(p1.x) && std::isfinite(p1.y));
  return std::tie(p0.x, p0.y) < std::tie(p1.x, p1.y);
}

}  // namespace flbool
