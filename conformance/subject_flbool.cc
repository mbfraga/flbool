// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Runs the cases against flbool, through its public API only

#include "boolcases.h"

#include <flbool/fl_boolean_op.h>

using namespace boolcases;

namespace {

struct Source : flbool::IPathSource {
  explicit Source(const Path &p) : path(p) {}

  void stream_to(flbool::IPathSink &sink) const override {
    for (const auto &c : path) {
      switch (c.type) {
        case 'M':
          sink.move_to(c.p.x, c.p.y);
          break;
        case 'L':
          sink.line_to(c.p.x, c.p.y);
          break;
        case 'Q':
          sink.quad_to(c.c0.x, c.c0.y, c.p.x, c.p.y);
          break;
        case 'C':
          sink.cubic_to(c.c0.x, c.c0.y, c.c1.x, c.c1.y, c.p.x, c.p.y);
          break;
        default:
          sink.close();
      }
    }
  }

  const Path &path;
};

struct Sink : flbool::IPathSink {
  void move_to(double x, double y) override {
    path.push_back({'M', {}, {}, {x, y}});
  }
  void line_to(double x, double y) override {
    path.push_back({'L', {}, {}, {x, y}});
  }
  void quad_to(double c0x, double c0y, double x, double y) override {
    path.push_back({'Q', {c0x, c0y}, {}, {x, y}});
  }
  void cubic_to(double c0x,
                double c0y,
                double c1x,
                double c1y,
                double x,
                double y) override {
    path.push_back({'C', {c0x, c0y}, {c1x, c1y}, {x, y}});
  }
  void conic_to(double, double, double, double, double) override {
    throw std::runtime_error("a conic, but the cases have none");
  }
  void close() override { path.push_back({'Z', {}, {}, {}}); }

  Path path;
};

flbool::WindingOperator convert(Fill fill) {
  switch (fill) {
    case Fill::EvenOdd:
      return flbool::WindingOperator::EvenOdd;
    case Fill::Positive:
      return flbool::WindingOperator::Positive;
    case Fill::Negative:
      return flbool::WindingOperator::Negative;
    default:
      return flbool::WindingOperator::NonZero;
  }
}

flbool::BooleanOperator convert(Op op) {
  switch (op) {
    case Op::Intersection:
      return flbool::BooleanOperator::Intersection;
    case Op::Xor:
      return flbool::BooleanOperator::Exclusion;
    case Op::AMinusB:
      return flbool::BooleanOperator::AWithoutB;
    case Op::BMinusA:
      return flbool::BooleanOperator::BWithoutA;
    default:
      return flbool::BooleanOperator::Union;
  }
}

std::optional<Path> run(const Case &c, Op op) {
  flbool::BooleanOptions options;
  options.m_operator = convert(op);
  options.m_winding_opA = convert(c.fill_a);
  options.m_winding_opB = convert(c.fill_b);
  // These are the defaults of flbool at the default tolerance of a case (0.1).
  // The sum of all steps should stay well within what the case allows.
  options = options.with_pixel_tolerance(c.tolerance * 10);

  const Source a(c.a);
  const Source b(c.b);
  Sink sink;
  switch (flbool::boolean_op({&a, &b}, options, &sink)) {
    case flbool::BooleanStatus::Ok:
      return sink.path;
    case flbool::BooleanStatus::NoResult:
      throw std::runtime_error("no result");
    case flbool::BooleanStatus::InvalidTolerance:
      throw std::runtime_error("invalid tolerance");
    case flbool::BooleanStatus::InvalidCoordinate:
      throw std::runtime_error("invalid coordinate");
  }
  return std::nullopt;
}

}  // namespace

int main(int argc, char **argv) {
  return run_main(argc, argv, {"flbool", Fill::NonZero, run});
}
