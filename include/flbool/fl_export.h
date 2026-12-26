/* Copyright (C) 2026 Martin Fraga
 * This Source Code is subject to the LGPLv3 license.
 *
 * Author: Martin B. Fraga
 */

#pragma once

/* Marks what a shared library makes public. CMake defines both FLBOOL_SHARED,
 * and flbool_EXPORTS while it builds the library. */
#if defined(_WIN32) && defined(FLBOOL_SHARED)
#if defined(flbool_EXPORTS)
#define FLBOOL_API __declspec(dllexport)
#else
#define FLBOOL_API __declspec(dllimport)
#endif
#elif defined(__GNUC__)
#define FLBOOL_API __attribute__((visibility("default")))
#else
#define FLBOOL_API
#endif
