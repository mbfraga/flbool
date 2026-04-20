// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <cstddef>

namespace flbool {

/// Defines a path sink, allowing external paths to be written to
/// with internal algorithms.
class IPathSink {
public:
  virtual ~IPathSink() = default;

  virtual void move_to(double x, double y) = 0;
  virtual void line_to(double x, double y) = 0;
  virtual void quad_to(double c0x, double c0y, double x, double y) = 0;
  virtual void cubic_to(double c0x, double c0y, double c1x, double c1y,
                        double x, double y) = 0;
  virtual void close() = 0;
};

/// Defines a path source, allowing external representations to be
/// used with public algorithms
class IPathSource {
public:
  virtual ~IPathSource() = default;

  /// Number of commands in source, if 0, source is considered empty
  virtual size_t number_of_commands() const = 0;

  /// Override to define how source writes to a sink
  virtual void stream_to(IPathSink &sink) const = 0;
};

} // namespace flbool
