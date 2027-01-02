// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

namespace flbool {

/// Which part of which curve of the input a segment of the result comes from
struct SegmentSource {
  /// Index into the paths of the operation. -1 if it is not known.
  int m_path = -1;

  /// Index of the command that drew the curve. Every call to the sink counts,
  /// including `move_to` and `close`. The line that closes a figure belongs to
  /// its `close`, or to nothing (-1) if the figure was left open.
  int m_command = -1;

  // Part of the curve, in the direction of the result. So `m_t1` is less than
  // `m_t0` if that is the other way. Only estimates for a curve that turns back
  // on a straight line, which is replaced by lines. A part of a conic is
  // written with a single weight, so times within it do not change linearly
  // with those of the whole one. The ones here are still right.
  double m_t0 = 0.0;
  double m_t1 = 1.0;
};

/// Defines a path sink, allowing internal algorithms to write to external
/// paths.
class IPathSink {
 public:
  virtual ~IPathSink() = default;

  virtual void move_to(double x, double y) = 0;
  virtual void line_to(double x, double y) = 0;
  virtual void quad_to(double c0x, double c0y, double x, double y) = 0;
  virtual void cubic_to(double c0x,
                        double c0y,
                        double c1x,
                        double c1y,
                        double x,
                        double y) = 0;

  /// Quad with a weight for its control point, which has to be positive and
  /// finite. 1 is a quad, less is an arc of an ellipse, and more a hyperbola.
  ///
  /// For an arc of a circle or ellipse, the control point is where the tangents
  /// at its ends cross, and the weight is the cosine of half its angle. So
  /// larger arcs have to be split below 180 degrees, best at 90.
  ///
  /// Results only have conics where the input has them.
  virtual void conic_to(double c0x,
                        double c0y,
                        double x,
                        double y,
                        double weight) = 0;
  virtual void close() = 0;

  /// Called right before each line or curve of a result, but not before
  /// `close`, which never adds a line there. Does nothing by default.
  ///
  /// The ends of the segment are close to that part of the curve, but not
  /// exactly on it, as points are rounded. Where outlines almost overlap, one
  /// segment can replace pieces of several curves, but has only one source.
  virtual void source(const SegmentSource & /*source*/) {}
};

/// Defines a path source, allowing external representations to be
/// used with public algorithms.
class IPathSource {
 public:
  virtual ~IPathSource() = default;

  /// Override to define how source writes to a sink
  virtual void stream_to(IPathSink &sink) const = 0;
};

}  // namespace flbool
