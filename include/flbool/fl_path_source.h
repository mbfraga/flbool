// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <cstddef>

namespace flbool {

// Publicly exposed
class IPathSink {
public:
    virtual ~IPathSink() = default;

    virtual void moveTo(double x, double y) = 0;
    virtual void lineTo(double x, double y) = 0;
    virtual void quadTo(double c0x, double c0y, double x, double y) = 0;
    virtual void cubicTo(double c0x, double c0y, double c1x, double c1y, double x, double y) = 0;
    virtual void close() = 0;
};

class IPathSource {
public:
    virtual ~IPathSource() = default;

    virtual size_t numberOfCommands() const = 0;
    // The "Bridge" method
    virtual void streamTo(IPathSink& sink) const = 0;
};

}
