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

  LineOrMonoQuad() : mData{Segment{}} {}
  LineOrMonoQuad(const Segment& seg) : mData(seg) {}
  LineOrMonoQuad(const Bezier2& seg) : mData(seg) {}

  [[nodiscard]] inline LineOrMonoQuad with_new_endpoints(
      const Point& p0, const Point& pn) const {
    return std::visit(
        [&](auto&& c) -> LineOrMonoQuad {
          using T = std::decay_t<decltype(c)>;
          if constexpr (std::is_same_v<T, Bezier2>) {
            // TODO -- Realistically needs to be re-checked and possibly split?
            return {Bezier2(p0, c.p1(), pn)};
          }
          return {Segment(c.p0(), c.pn())};
        },
        mData);
  }

  [[nodiscard]] inline bool is_point() const {
    return std::visit([](auto&& c) { return epsilon_equals(c.p0(), c.pn()); },
                      mData);
  }

  [[nodiscard]] inline bool is_line() const {
    return std::holds_alternative<Segment>(mData);
  }

  [[nodiscard]] inline Segment segment() const {
    return std::visit([](auto&& c) { return Segment(c.p0(), c.pn()); }, mData);
  }

  [[nodiscard]] inline Point p0() const {
    return std::visit([](auto&& c) { return c.p0(); }, mData);
  }

  [[nodiscard]] inline Point pn() const {
    return std::visit([](auto&& c) { return c.pn(); }, mData);
  }

  [[nodiscard]] inline const Segment* asLine() const {
    return std::get_if<Segment>(&mData);
  }

  [[nodiscard]] inline const Bezier2* asMonotonicQuad() const {
    return std::get_if<Bezier2>(&mData);
  }

  static LineOrMonoQuad makeLine(const Segment& seg) { return {seg}; }

  static LineOrMonoQuad makeLine(const Point& p0, const Point& p1) {
    return {Segment(p0, p1)};
  }

  static LineOrMonoQuad makeQuad(const Point& p0, const Point& p1,
                                 const Point& p2) {
    return {Bezier2(p0, p1, p2)};
  }

  DataT mData;
};

}  // namespace flbool
