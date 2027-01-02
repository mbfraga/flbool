// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <variant>

#include "fl_bezier.h"

namespace flbool {

struct Conic;

/// Part of a cubic or conic that is monotonic in x and y. The curve itself is
/// stored elsewhere, as it is large and most are never needed.
template <typename CurveT>
struct MonoCurveRef {
  [[nodiscard]] Point p0() const { return m_p0; }
  [[nodiscard]] Point pn() const { return m_pn; }

  Point m_p0;
  Point m_pn;
  int m_index;
};

using MonoCubicRef = MonoCurveRef<Bezier3>;
using MonoConicRef = MonoCurveRef<Conic>;

/// Holds either a line, or a quad, cubic or conic that is monotonic in x and y.
///
/// Monotonicity is not enforced here, `simplify_to_monotonic` provides it. It
/// holds up to rounding, so allow for a small margin when relying on it.
struct LineOrMonoCurve {
  using DataT = std::variant<Segment, Bezier2, MonoCubicRef, MonoConicRef>;

  LineOrMonoCurve(const Segment &seg) : m_data(seg) {}
  LineOrMonoCurve(const Bezier2 &seg) : m_data(seg) {}
  LineOrMonoCurve(const MonoCubicRef &seg) : m_data(seg) {}
  LineOrMonoCurve(const MonoConicRef &seg) : m_data(seg) {}

  [[nodiscard]] inline bool is_line() const noexcept {
    return std::holds_alternative<Segment>(m_data);
  }

  [[nodiscard]] inline Point p0() const {
    return std::visit([](auto &&c) { return c.p0(); }, m_data);
  }

  [[nodiscard]] inline Point pn() const {
    return std::visit([](auto &&c) { return c.pn(); }, m_data);
  }

  /// The line itself, or the chord of the curve
  [[nodiscard]] inline Segment segment() const {
    return std::visit([](auto &&c) { return Segment(c.p0(), c.pn()); }, m_data);
  }

  [[nodiscard]] inline const Segment *as_line() const {
    return std::get_if<Segment>(&m_data);
  }

  [[nodiscard]] inline const Bezier2 *as_monotonic_quad() const {
    return std::get_if<Bezier2>(&m_data);
  }

  [[nodiscard]] inline const MonoCubicRef *as_monotonic_cubic() const {
    return std::get_if<MonoCubicRef>(&m_data);
  }

  [[nodiscard]] inline const MonoConicRef *as_monotonic_conic() const {
    return std::get_if<MonoConicRef>(&m_data);
  }

  DataT m_data;
};

}  // namespace flbool
