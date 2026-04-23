// Copyright (C) 2025 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <variant>

#include "fl_bezier.h"

namespace flbool {

/// Defines a Container for either a Line, or a Monotonic quadratic bezier
/// Monotonicity is not enforced by this struct
struct LineOrMonoQuad {
  using DataT = std::variant<Segment, Bezier2>;

  LineOrMonoQuad() : m_data{Segment{}} {}
  LineOrMonoQuad(const Segment &seg) : m_data(seg) {}
  LineOrMonoQuad(const Bezier2 &seg) : m_data(seg) {}

  [[nodiscard]] inline bool is_point() const {
    return std::visit([](auto &&c) { return epsilon_equals(c.p0(), c.pn()); },
                      m_data);
  }

  [[nodiscard]] inline bool is_line() const noexcept {
    return std::holds_alternative<Segment>(m_data);
  }

  [[nodiscard]] inline bool is_quad() const noexcept {
    return std::holds_alternative<Bezier2>(m_data);
  }

  [[nodiscard]] inline Point p0() const {
    return std::visit([](auto &&c) { return c.p0(); }, m_data);
  }

  [[nodiscard]] inline Point pn() const {
    return std::visit([](auto &&c) { return c.pn(); }, m_data);
  }

  [[nodiscard]] inline Segment segment() const {
    return std::visit([](auto &&c) { return Segment(c.p0(), c.pn()); }, m_data);
  }

  [[nodiscard]] inline Rect bounds() const {
    return std::visit([](auto &&c) { return c.bounds(); }, m_data);
  }

  [[nodiscard]] inline const Segment *as_line() const {
    return std::get_if<Segment>(&m_data);
  }

  [[nodiscard]] inline const Bezier2 *as_monotonic_quad() const {
    return std::get_if<Bezier2>(&m_data);
  }

  static LineOrMonoQuad make_line(const Segment &seg) { return {seg}; }

  static LineOrMonoQuad make_line(const Point &p0, const Point &p1) {
    return {Segment(p0, p1)};
  }

  static LineOrMonoQuad make_quad(const Point &p0, const Point &p1,
                                  const Point &p2) {
    return {Bezier2(p0, p1, p2)};
  }

  DataT m_data;
};

} // namespace flbool
