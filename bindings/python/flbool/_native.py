# Copyright (C) 2026 Martin Fraga
# This Source Code is subject to the LGPLv3 license.
#
# Author: Martin B. Fraga

"""The C API as it is declared in `flbool.h`, which has to match."""

import ctypes
import pathlib
import struct
import sys
from ctypes import POINTER, c_double, c_int, c_int32, c_size_t, c_uint8, c_void_p


class Path(ctypes.Structure):
    _fields_ = [
        ("cmds", POINTER(c_uint8)),
        ("cmd_count", c_size_t),
        ("coords", POINTER(c_double)),
        ("coord_count", c_size_t),
        ("weights", POINTER(c_double)),
        ("weight_count", c_size_t),
    ]


class Options(ctypes.Structure):
    _fields_ = [
        ("size", c_size_t),
        ("op", c_int32),
        ("winding_a", c_int32),
        ("winding_b", c_int32),
        ("stitch", c_int32),
        ("remove_slivers", c_int32),
        ("flatten_tolerance", c_double),
        ("simplify_tolerance", c_double),
        ("snap_round_tolerance", c_double),
        ("split_quad_tolerance", c_double),
    ]


class Source(ctypes.Structure):
    _fields_ = [
        ("path", c_int32),
        ("command", c_int32),
        ("t0", c_double),
        ("t1", c_double),
    ]


# The same layout, to read many at once
SOURCE_STRUCT = struct.Struct("".join(kind._type_ for _, kind in Source._fields_))


class Rect(ctypes.Structure):
    _fields_ = [
        ("left", c_double),
        ("top", c_double),
        ("right", c_double),
        ("bottom", c_double),
    ]


OUT_OF_MEMORY = 100

ERRORS = {
    1: "no result",
    2: "a tolerance is not positive, too small, or not finite",
    3: "a coordinate is NaN, infinite or too large, or a weight is not positive and"
    " finite",
    101: "a path has an unknown command, or the wrong number of coordinates or weights",
    102: "an option has an unknown value",
}


def _check(status, _function, _arguments):
    if status == OUT_OF_MEMORY:
        raise MemoryError
    if status != 0:
        raise ValueError(ERRORS.get(status, f"unknown error {status}"))


def _load():
    if sys.platform == "win32":
        name = "flbool.dll"
    elif sys.platform == "darwin":
        name = "libflbool.dylib"
    else:
        name = "libflbool.so"
    # Editable installs have the library in another directory than this file
    for directory in sys.modules[__package__].__path__:
        path = pathlib.Path(directory, name)
        if path.exists():
            return ctypes.CDLL(str(path))
    raise ImportError(f"{name} is not in the package")


_lib = _load()


def _declare(name, restype, *arguments):
    function = getattr(_lib, name)
    function.argtypes = arguments
    function.restype = restype
    return function


def _declare_checked(name, *arguments):
    """A function that returns a status, which is raised if it is an error"""
    function = _declare(name, c_int, *arguments)
    function.errcheck = _check
    return function


_PathP = POINTER(Path)
_OptionsP = POINTER(Options)
_ResultP = POINTER(c_void_p)

boolean_op = _declare_checked(
    "flbool_boolean_op", _PathP, c_size_t, _OptionsP, _ResultP
)
clip_lines = _declare_checked(
    "flbool_clip_lines", _PathP, _PathP, c_int32, _OptionsP, _ResultP
)
has_area = _declare_checked(
    "flbool_has_area", _PathP, c_size_t, _OptionsP, POINTER(c_int32)
)
signed_area = _declare_checked("flbool_signed_area", _PathP, POINTER(c_double))
bounds = _declare_checked("flbool_bounds", _PathP, POINTER(Rect))
winding_at = _declare_checked(
    "flbool_winding_at", _PathP, c_double, c_double, POINTER(c_int32)
)
contains = _declare_checked(
    "flbool_contains", _PathP, c_double, c_double, c_int32, POINTER(c_int32)
)

options_init = _declare("flbool_options_init", None, _OptionsP, c_size_t)
result_path = _declare("flbool_result_path", Path, c_void_p)
result_sources = _declare("flbool_result_sources", POINTER(Source), c_void_p)
result_free = _declare("flbool_result_free", None, c_void_p)


def default_options():
    options = Options()
    options_init(options, ctypes.sizeof(options))
    return options
