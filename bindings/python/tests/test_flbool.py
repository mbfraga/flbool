# Copyright (C) 2026 Martin Fraga
# This Source Code is subject to the LGPLv3 license.
#
# Author: Martin B. Fraga

"""Checks the Python package. Whether results are right in general is up to the
tests of the C++ API."""

import ctypes
import math
import pathlib
import re
import unittest
from array import array
from concurrent.futures import ThreadPoolExecutor

import flbool
from flbool import ClipSide, Command, Operator, Options, Path, Winding, _native

try:
    import numpy
except ImportError:
    numpy = None

# For a quarter of a circle
WEIGHT = math.sqrt(0.5)

HEADER = pathlib.Path(__file__).parents[3] / "include/flbool/flbool.h"


def rect(x, y, size=20):
    return Path.polygon([(x, y), (x + size, y), (x + size, y + size), (x, y + size)])


def circle(radius, angle=0.0):
    # Every second point is a control point, on the corners of a square around it
    points = []
    for i in range(9):
        distance = radius * (math.sqrt(2) if i % 2 else 1)
        a = angle + i * math.pi / 4
        points.append((distance * math.cos(a), distance * math.sin(a)))
    path = Path().move_to(*points[0])
    for i in range(1, 9, 2):
        path.conic_to(*points[i], *points[i + 1], WEIGHT)
    return path.close()


class HeaderTest(unittest.TestCase):
    def test_values_match(self):
        expected = {
            name: int(value)
            for name, value in re.findall(
                r"FLBOOL_(\w+) = (\d+)", HEADER.read_text(encoding="utf-8")
            )
        }
        actual = {
            member.name: member.value
            for enum in (Command, Operator, Winding, ClipSide)
            for member in enum
        }
        statuses = {expected.pop(name) for name in list(expected) if name not in actual}
        self.assertEqual(actual, expected)
        self.assertEqual(statuses, {0, _native.OUT_OF_MEMORY, *_native.ERRORS})

    def test_all_functions_are_used(self):
        names = re.findall(r"\bflbool_(\w+)\(", HEADER.read_text(encoding="utf-8"))
        self.assertIn("boolean_op", names)
        for name in names:
            self.assertTrue(hasattr(_native, name), name)

    def test_structs_match(self):
        types = {
            "size_t": ctypes.c_size_t,
            "int32_t": ctypes.c_int32,
            "double": ctypes.c_double,
            "const uint8_t *": ctypes.POINTER(ctypes.c_uint8),
            "const double *": ctypes.POINTER(ctypes.c_double),
        }
        header = HEADER.read_text(encoding="utf-8")
        header = re.sub(r"/\*.*?\*/", "", header, flags=re.S)
        structs = re.findall(r"typedef struct \{(.*?)\} flbool_(\w+);", header, re.S)
        self.assertEqual(
            {name for _, name in structs}, {"path", "options", "source", "rect"}
        )
        for body, name in structs:
            with self.subTest(name):
                fields = [
                    (field, types[kind.strip()])
                    for kind, field in re.findall(r"([^;]+?)(\w+);", body)
                ]
                self.assertEqual(getattr(_native, name.title())._fields_, fields)


class PathTest(unittest.TestCase):
    def test_build(self):
        path = Path().move_to(0, 1).line_to(2, 3).quad_to(4, 5, 6, 7)
        path.cubic_to(8, 9, 10, 11, 12, 13).close()
        self.assertEqual(path, Path([0, 1, 2, 3, 4], range(14)))
        self.assertEqual(eval(repr(path)), path)
        self.assertEqual(
            list(path),
            [
                (Command.MOVE_TO, (0, 1)),
                (Command.LINE_TO, (2, 3)),
                (Command.QUAD_TO, (4, 5, 6, 7)),
                (Command.CUBIC_TO, (8, 9, 10, 11, 12, 13)),
                (Command.CLOSE, ()),
            ],
        )
        self.assertNotEqual(path, Path())

    def test_build_conics(self):
        path = Path().move_to(0, 1).conic_to(2, 3, 4, 5, 0.5).line_to(6, 7)
        path.conic_to(8, 9, 10, 11, 2)
        self.assertEqual(path, Path([0, 5, 1, 5], range(12), [0.5, 2]))
        self.assertEqual(
            list(path),
            [
                (Command.MOVE_TO, (0, 1)),
                (Command.CONIC_TO, (2, 3, 4, 5, 0.5)),
                (Command.LINE_TO, (6, 7)),
                (Command.CONIC_TO, (8, 9, 10, 11, 2)),
            ],
        )
        self.assertEqual(eval(repr(path)), path)
        self.assertNotEqual(path, Path(path.cmds, path.coords, [0.5, 1]))

    def test_not_a_number_adds_nothing(self):
        path = Path()
        with self.assertRaises(TypeError):
            path.move_to(1, "2")
        with self.assertRaises(TypeError):
            path.conic_to(1, 2, 3, 4, "5")
        self.assertEqual(path, Path())

    def test_arrays_in_use(self):
        for name in ("cmds", "coords"):
            path = rect(0, 0)
            with memoryview(getattr(path, name)), self.assertRaises(BufferError):
                path.line_to(1, 1)
            self.assertEqual(path, rect(0, 0))

        for name in ("cmds", "coords", "weights"):
            path = circle(10)
            with memoryview(getattr(path, name)), self.assertRaises(BufferError):
                path.conic_to(1, 1, 2, 2, 1)
            self.assertEqual(path, circle(10))

        # The converted path keeps the arrays in use
        path = rect(0, 0)
        native = flbool._native_paths([path])
        with self.assertRaises(BufferError):
            path.line_to(1, 1)
        del native
        path.line_to(1, 1)

    def test_polygon(self):
        self.assertEqual(Path.polygon([]), Path())
        self.assertEqual(rect(0, 0).cmds.tolist(), [0, 1, 1, 1, 4])

    def test_other_arrays(self):
        path = Path(b"\0\1", array("f", [1, 2, 3, 4]))
        self.assertEqual(path, Path([0, 1], [1, 2, 3, 4]))

    @unittest.skipUnless(numpy, "needs NumPy")
    def test_numpy(self):
        points = numpy.array([[0.0, 0.0], [20, 0], [20, 20], [0, 20]])
        cmds = numpy.array([0, 1, 1, 1, 4], dtype=numpy.uint8)
        self.assertEqual(Path(cmds, points), rect(0, 0))
        # Not contiguous, and other types
        self.assertEqual(Path(cmds, points[:, ::-1]).coords[2:4].tolist(), [0, 20])
        self.assertEqual(
            Path(cmds.astype(int), points.ravel().astype("f4")), rect(0, 0)
        )
        back = numpy.asarray(rect(0, 0).coords).reshape(-1, 2)
        self.assertTrue((back == points).all())


class OperationTest(unittest.TestCase):
    def test_operators(self):
        paths = [rect(0, 0), rect(10, 10)]
        for op, area in (
            (Operator.UNION, 700),
            (Operator.INTERSECTION, 100),
            (Operator.EXCLUSION, 600),
            (Operator.A_WITHOUT_B, 300),
            (Operator.B_WITHOUT_A, 300),
        ):
            with self.subTest(op):
                result = flbool.boolean_op(paths, op)
                self.assertAlmostEqual(flbool.signed_area(result), area)

    def test_no_paths(self):
        for paths in ([], [Path()], [Path(), Path()]):
            self.assertEqual(flbool.boolean_op(paths, Operator.UNION), Path())
            self.assertFalse(flbool.has_area(paths, Operator.UNION))

    def test_generator(self):
        paths = (rect(x, 0) for x in range(0, 100, 10))
        result = flbool.boolean_op(paths, Operator.UNION)
        self.assertEqual(flbool.bounds(result), (0, 0, 110, 20))

    def test_sources(self):
        paths = [rect(0, 0), rect(10, 10)]
        path, sources = flbool.boolean_op_with_sources(paths, Operator.INTERSECTION)
        self.assertEqual(path, flbool.boolean_op(paths, Operator.INTERSECTION))
        self.assertEqual(len(sources), len(path.cmds))
        for (cmd, _), source in zip(path, sources):
            if cmd == Command.LINE_TO:
                self.assertIn(source.path, (0, 1))
                self.assertAlmostEqual(source.t1 - source.t0, 0.5, 3)
            else:
                self.assertEqual(source.path, -1)

    def test_conics(self):
        area = 100 * math.pi
        self.assertAlmostEqual(flbool.signed_area(circle(10)), area)
        for value, expected in zip(flbool.bounds(circle(10, 0.5)), (-10, -10, 10, 10)):
            self.assertAlmostEqual(value, expected)
        # Between the circle and the lines between its points
        self.assertTrue(flbool.contains(circle(10), 7, 7))
        self.assertEqual(flbool.winding_at(circle(10), 7.1, 7.1), 0)

        # A rotated circle is equal to itself
        paths = [circle(10), circle(10, 0.5)]
        self.assertFalse(flbool.has_area(paths, Operator.EXCLUSION))
        result = flbool.boolean_op(paths, Operator.UNION)
        self.assertEqual(result.cmds.count(Command.CONIC_TO), 4)
        self.assertEqual(len(result.weights), 4)
        self.assertAlmostEqual(flbool.signed_area(result), area, 3)

        # The result can be used again
        half = Path.polygon([(-20, 0), (20, 0), (20, 20), (-20, 20)])
        result = flbool.boolean_op([result, half], Operator.INTERSECTION)
        self.assertAlmostEqual(flbool.signed_area(result), area / 2, 3)

        line = Path().move_to(-20, 0).line_to(20, 0)
        clipped = flbool.clip_lines(line, circle(10))
        for value, expected in zip(clipped.coords, (-10, 0, 10, 0), strict=True):
            self.assertAlmostEqual(value, expected, 3)

    def test_options(self):
        # The square in the middle has a winding number of 2
        nested = rect(0, 0, 30)
        for cmd, coords in rect(10, 10, 10):
            nested._add(cmd, *coords)
        options = Options(winding_a=Winding.EVEN_ODD)
        for opts, area in ((None, 900), (options, 800)):
            result = flbool.boolean_op([nested], Operator.UNION, opts)
            self.assertAlmostEqual(flbool.signed_area(result), area)

        # Smaller than the default grid
        tiny = [rect(0, 0, 2e-5), rect(1e-5, 1e-5, 2e-5)]
        self.assertFalse(flbool.has_area(tiny, Operator.INTERSECTION))
        options = options.with_pixel_tolerance(1e-6)
        self.assertEqual(options.winding_a, Winding.EVEN_ODD)
        self.assertTrue(flbool.has_area(tiny, Operator.INTERSECTION, options))

    def test_clip_lines(self):
        line = Path().move_to(-10, 5).line_to(30, 5)
        area = rect(0, 0)
        self.assertEqual(
            flbool.clip_lines(line, area), Path().move_to(0, 5).line_to(20, 5)
        )
        path, sources = flbool.clip_lines_with_sources(line, area, ClipSide.OUTSIDE)
        self.assertEqual(path.cmds.tolist(), [0, 1, 0, 1])
        self.assertEqual([s.path for s in sources], [-1, 0, -1, 0])
        self.assertAlmostEqual(sources[3].t0, 0.75, 3)

    def test_queries(self):
        path = rect(10, 10)
        self.assertEqual(flbool.signed_area(path), 400)
        self.assertEqual(flbool.bounds(path), flbool.Rect(10, 10, 30, 30))
        self.assertIsNone(flbool.bounds(Path()))
        self.assertEqual(flbool.winding_at(path, 15, 20), 1)
        self.assertIs(flbool.contains(path, 15, 20), True)
        self.assertIs(flbool.contains(path, 15, 20, Winding.NEGATIVE), False)
        self.assertIs(flbool.contains(path, 5, 20), False)

    def test_errors(self):
        good = rect(0, 0)
        for bad in (
            Path([0], [1]),
            Path([6]),
            Path([0], [math.nan, 0]),
            Path([0, 5], range(6)),  # No weight
            Path([0, 1], range(4), [1]),  # No conic
            Path([0, 5], range(6), [0]),
            Path([0, 5], range(6), [math.inf]),
        ):
            with self.subTest(bad), self.assertRaises(ValueError):
                flbool.boolean_op([good, bad], Operator.UNION)
        with self.assertRaises(ValueError):
            flbool.boolean_op([good], 5)
        with self.assertRaises(ValueError):
            flbool.boolean_op([good], Operator.UNION, Options(snap_round_tolerance=0))
        with self.assertRaises(ValueError):
            flbool.contains(good, 0, 0, 4)
        with self.assertRaises(ValueError):
            flbool.clip_lines(good, good, 2)

    def test_paths_can_grow_afterwards(self):
        # Arrays cannot be resized while the library uses them
        path = rect(0, 0)
        flbool.boolean_op([path], Operator.UNION)
        flbool.clip_lines(path, path)
        flbool.bounds(path)
        path.move_to(0, 0)

    def test_threads(self):
        paths = [rect(0, 0), rect(10, 10)]
        expected = flbool.boolean_op(paths, Operator.EXCLUSION)
        with ThreadPoolExecutor(8) as pool:
            for result in pool.map(
                lambda _: flbool.boolean_op(paths, Operator.EXCLUSION), range(500)
            ):
                self.assertEqual(result, expected)


if __name__ == "__main__":
    unittest.main()
