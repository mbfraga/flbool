// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <cstddef>

namespace flbool {

/// Defines a path sink
class IPathSink {
public:
    virtual ~IPathSink() = default;

    virtual void moveTo(double x, double y) = 0;
    virtual void lineTo(double x, double y) = 0;
    virtual void quadTo(double c0x, double c0y, double x, double y) = 0;
    virtual void cubicTo(double c0x, double c0y, double c1x, double c1y, double x, double y) = 0;
    virtual void close() = 0;
};

/// Defines a path source, which
class IPathSource {
public:
    virtual ~IPathSource() = default;

    /// Number of commands in source, if 0, source is considered empty
    virtual size_t numberOfCommands() const = 0;

    /// Override to define how source writes to a sink
    virtual void streamTo(IPathSink& sink) const = 0;
};

}
