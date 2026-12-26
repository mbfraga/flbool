#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include <blend2d/blend2d.h>

/// Blend2D initializes itself, but not when linked statically to WebAssembly
static const BLRuntimeInitializer blend2dInitializer;
