# Copyright (C) 2026 Martin Fraga
# This Source Code is subject to the LGPLv3 license.
#
# Author: Martin B. Fraga

"""Boolean operations on 2D paths made of lines, Béziers and conics.

Invalid input raises a `ValueError`. Functions do not hold the GIL while they
work, so several threads can use them at once.
"""

from __future__ import annotations

import ctypes
import dataclasses
import enum
from array import array
from collections.abc import Iterable, Iterator
from typing import NamedTuple

from . import _native

__all__ = [
    "ClipSide",
    "Command",
    "Operator",
    "Options",
    "Path",
    "Rect",
    "Source",
    "Winding",
    "boolean_op",
    "boolean_op_with_sources",
    "bounds",
    "clip_lines",
    "clip_lines_with_sources",
    "contains",
    "has_area",
    "signed_area",
    "winding_at",
]


class Command(enum.IntEnum):
    """Commands of a path"""

    MOVE_TO = 0  # 1 point: start of a figure
    LINE_TO = 1  # 1 point: end
    QUAD_TO = 2  # 2 points: control point, end
    CUBIC_TO = 3  # 3 points: both control points, end
    CLOSE = 4  # No points
    CONIC_TO = 5  # 2 points: control point, end. Also has a weight.


class Operator(enum.IntEnum):
    UNION = 0
    INTERSECTION = 1
    EXCLUSION = 2
    A_WITHOUT_B = 3
    B_WITHOUT_A = 4


class Winding(enum.IntEnum):
    """Decides what is inside of a path"""

    NON_ZERO = 0
    EVEN_ODD = 1
    POSITIVE = 2
    NEGATIVE = 3


class ClipSide(enum.IntEnum):
    """Which parts of clipped lines to keep. Those on the outline are inside."""

    INSIDE = 0
    OUTSIDE = 1


# Numbers per command
_COORD_COUNTS = (2, 2, 4, 6, 0, 4)


def _to_array(typecode: str, values: Iterable) -> array:
    result = array(typecode)
    try:
        view = memoryview(values)  # type: ignore[arg-type]
    except TypeError:
        view = None
    if view is not None and view.format == typecode:
        # Copies NumPy arrays of any shape at once. Only contiguous ones that are
        # not empty can be cast, others need another copy.
        can_cast = view.c_contiguous and view.nbytes > 0
        result.frombytes(view.cast("B") if can_cast else view.tobytes())
    else:
        result.extend(iter(values))
    return result


class Path:
    """Figures made of lines and curves.

    `cmds` has the commands, and `coords` the x and y of all of their points, one
    after the other. `weights` has one number for each conic, in the same order. All
    are of the type `array.array`, which NumPy can use without a copy:
    `numpy.asarray(path.coords).reshape(-1, 2)`. Nothing can be added to a path while
    such an array exists.
    """

    __slots__ = ("cmds", "coords", "weights")
    __hash__ = None  # type: ignore[assignment]

    def __init__(
        self,
        cmds: Iterable[int] = (),
        coords: Iterable[float] = (),
        weights: Iterable[float] = (),
    ):
        """Copies all of them. A NumPy array of doubles can have any shape."""
        self.cmds = _to_array("B", cmds)
        self.coords = _to_array("d", coords)
        self.weights = _to_array("d", weights)

    @classmethod
    def polygon(cls, points: Iterable[tuple[float, float]]) -> Path:
        """A closed figure with a line between all points"""
        path = cls()
        for x, y in points:
            path.coords.append(x)
            path.coords.append(y)
        if path.coords:
            path.cmds.append(Command.MOVE_TO)
            path.cmds.extend([Command.LINE_TO] * (len(path.coords) // 2 - 1))
            path.cmds.append(Command.CLOSE)
        return path

    def move_to(self, x: float, y: float) -> Path:
        return self._add(Command.MOVE_TO, x, y)

    def line_to(self, x: float, y: float) -> Path:
        return self._add(Command.LINE_TO, x, y)

    def quad_to(self, cx: float, cy: float, x: float, y: float) -> Path:
        return self._add(Command.QUAD_TO, cx, cy, x, y)

    def cubic_to(
        self, c0x: float, c0y: float, c1x: float, c1y: float, x: float, y: float
    ) -> Path:
        return self._add(Command.CUBIC_TO, c0x, c0y, c1x, c1y, x, y)

    def conic_to(self, cx: float, cy: float, x: float, y: float, weight: float) -> Path:
        """Quad with a weight for its control point, which has to be positive.

        For an arc of a circle or ellipse, the control point is where the tangents at
        its ends cross, and the weight is the cosine of half its angle. So larger arcs
        have to be split below 180 degrees, best at 90.
        """
        return self._add(Command.CONIC_TO, cx, cy, x, y, weights=(weight,))

    def close(self) -> Path:
        return self._add(Command.CLOSE)

    def _add(self, cmd: Command, *coords: float, weights: Iterable[float] = ()) -> Path:
        # Either adds everything or nothing: not if a coordinate or weight is not a
        # number, or if one of the arrays is in use
        new_coords = array("d", coords)
        new_weights = array("d", weights)
        old_count = len(self.coords)
        self.cmds.append(cmd)
        try:
            self.coords.extend(new_coords)
            self.weights.extend(new_weights)
        except BufferError:
            self.cmds.pop()
            if len(self.coords) > old_count:
                del self.coords[old_count:]
            raise
        return self

    def __iter__(self) -> Iterator[tuple[Command, tuple[float, ...]]]:
        """Every command with its coordinates, and the weight at the end for conics.

        So these are the arguments of the method that adds the command.
        """
        start = 0
        conic = 0
        for value in self.cmds:
            cmd = Command(value)
            end = start + _COORD_COUNTS[cmd]
            numbers = tuple(self.coords[start:end])
            if cmd == Command.CONIC_TO:
                numbers += tuple(self.weights[conic : conic + 1])
                conic += 1
            yield cmd, numbers
            start = end

    def __eq__(self, other: object) -> bool:
        """Whether both are drawn in the same way, not only the same area"""
        if not isinstance(other, Path):
            return NotImplemented
        return (
            self.cmds == other.cmds
            and self.coords == other.coords
            and self.weights == other.weights
        )

    def __repr__(self) -> str:
        weights = f", {self.weights.tolist()}" if self.weights else ""
        return f"Path({self.cmds.tolist()}, {self.coords.tolist()}{weights})"


_DEFAULTS = _native.default_options()


@dataclasses.dataclass(frozen=True)
class Options:
    """How to perform an operation.

    Tolerances are in the units of the paths, except for `flatten_tolerance`. The
    defaults are meant for units of about a pixel. For anything else, use
    `with_pixel_tolerance`. `BooleanOptions` in `fl_base_types.h` has details.
    """

    winding_a: Winding = Winding(_DEFAULTS.winding_a)  # Of the first path
    winding_b: Winding = Winding(_DEFAULTS.winding_b)  # Of all other paths

    stitch: bool = bool(_DEFAULTS.stitch)

    # Removes thin regions and gaps between outlines that almost overlap
    remove_slivers: bool = bool(_DEFAULTS.remove_slivers)

    flatten_tolerance: float = _DEFAULTS.flatten_tolerance  # Relative to the grid
    simplify_tolerance: float = _DEFAULTS.simplify_tolerance

    # Size of the grid that points are rounded to while finding intersections
    snap_round_tolerance: float = _DEFAULTS.snap_round_tolerance

    split_quad_tolerance: float = _DEFAULTS.split_quad_tolerance

    def with_pixel_tolerance(self, pixel_size: float) -> Options:
        """The same options, with the default tolerances for a size of a pixel"""
        return dataclasses.replace(
            self,
            flatten_tolerance=_DEFAULTS.flatten_tolerance,
            simplify_tolerance=pixel_size * _DEFAULTS.simplify_tolerance,
            snap_round_tolerance=pixel_size * _DEFAULTS.snap_round_tolerance,
            split_quad_tolerance=pixel_size * _DEFAULTS.split_quad_tolerance,
        )


class Source(NamedTuple):
    """Which part of which curve a segment of a result comes from"""

    path: int  # Index into the paths of the operation, or -1
    command: int  # Index into the commands of that path, or -1
    t0: float  # Part of the curve. `t1` is less than `t0` if the result has the
    t1: float  # opposite direction. `SegmentSource` in C++ has details for conics.


class Rect(NamedTuple):
    left: float
    top: float  # Smallest y
    right: float
    bottom: float  # Largest y


def _native_path(path: Path) -> _native.Path:
    # Nothing can resize the arrays while these exist
    cmds = (ctypes.c_uint8 * len(path.cmds)).from_buffer(path.cmds)
    coords = (ctypes.c_double * len(path.coords)).from_buffer(path.coords)
    weights = (ctypes.c_double * len(path.weights)).from_buffer(path.weights)
    return _native.Path(cmds, len(cmds), coords, len(coords), weights, len(weights))


def _native_paths(paths: Iterable[Path]) -> ctypes.Array[_native.Path]:
    converted = [_native_path(path) for path in paths]
    return (_native.Path * len(converted))(*converted)


def _native_options(
    options: Options | None, op: Operator = Operator.UNION
) -> _native.Options:
    result = _native.default_options()
    result.op = Operator(op)
    if options is not None:
        # Both have the same names. Converting to the type of the default checks
        # the enums.
        for field in dataclasses.fields(options):
            value = getattr(options, field.name)
            setattr(result, field.name, type(field.default)(value))
    return result


def _copy(typecode: str, pointer, count: int) -> array:
    result = array(typecode)
    if count > 0:
        address = ctypes.addressof(pointer.contents)
        size = count * result.itemsize
        result.frombytes((ctypes.c_char * size).from_address(address))
    return result


def _read_path(result: ctypes.c_void_p) -> Path:
    native = _native.result_path(result)
    path = Path()
    path.cmds = _copy("B", native.cmds, native.cmd_count)
    path.coords = _copy("d", native.coords, native.coord_count)
    path.weights = _copy("d", native.weights, native.weight_count)
    return path


def _read_sources(result: ctypes.c_void_p) -> list[Source]:
    count = _native.result_path(result).cmd_count
    size = count * _native.SOURCE_STRUCT.size
    data = ctypes.string_at(_native.result_sources(result), size)
    # Much faster than reading the fields of every ctypes structure
    return list(map(Source._make, _native.SOURCE_STRUCT.iter_unpack(data)))


def _read_both(result: ctypes.c_void_p) -> tuple[Path, list[Source]]:
    return _read_path(result), _read_sources(result)


def _read_result(read, function, *arguments):
    """Calls a function that makes a result, and frees that after reading it"""
    result = ctypes.c_void_p()
    function(*arguments, result)
    try:
        return read(result)
    finally:
        _native.result_free(result)


def _boolean_op(paths, op, options, read):
    native = _native_paths(paths)
    return _read_result(
        read, _native.boolean_op, native, len(native), _native_options(options, op)
    )


def _clip_lines(lines, area, side, options, read):
    return _read_result(
        read,
        _native.clip_lines,
        _native_path(lines),
        _native_path(area),
        ClipSide(side),
        _native_options(options),
    )


def boolean_op(
    paths: Iterable[Path], op: Operator, options: Options | None = None
) -> Path:
    """Combines the areas of paths. Open figures are implicitly closed.

    With more than two paths, each one is combined with the result of the ones
    before it. With only one, `op` is ignored and the path is resolved, so that it
    does not cross itself.
    """
    return _boolean_op(paths, op, options, _read_path)


def boolean_op_with_sources(
    paths: Iterable[Path], op: Operator, options: Options | None = None
) -> tuple[Path, list[Source]]:
    """Like `boolean_op`, and tells which curve each command comes from.

    There is one source for every command of the result. Moves and closes do not
    come from a curve, so theirs have a path of -1.
    """
    return _boolean_op(paths, op, options, _read_both)


def clip_lines(
    lines: Path,
    area: Path,
    side: ClipSide = ClipSide.INSIDE,
    options: Options | None = None,
) -> Path:
    """The parts of lines and curves that are inside or outside of an area.

    Open figures of `lines` stay open. Of `options`, only the tolerances are used,
    and `winding_a` for `area`.
    """
    return _clip_lines(lines, area, side, options, _read_path)


def clip_lines_with_sources(
    lines: Path,
    area: Path,
    side: ClipSide = ClipSide.INSIDE,
    options: Options | None = None,
) -> tuple[Path, list[Source]]:
    """Like `clip_lines`, with sources as in `boolean_op_with_sources`.

    Their path is 0, for `lines`.
    """
    return _clip_lines(lines, area, side, options, _read_both)


def has_area(
    paths: Iterable[Path], op: Operator, options: Options | None = None
) -> bool:
    """Whether the result of `boolean_op` would have an area. Faster than that.

    - `INTERSECTION`: do A and B overlap? Not if they only touch.
    - `A_WITHOUT_B`: is a part of A outside of B? If not, A is inside of B.
    - `EXCLUSION`: is there a difference between A and B?
    """
    native = _native_paths(paths)
    result = ctypes.c_int32()
    _native.has_area(native, len(native), _native_options(options, op), result)
    return bool(result.value)


# The functions below read a path as it is drawn, without resolving it. They do
# not check coordinates and weights: if one is not valid, the answer has no meaning.


def signed_area(path: Path) -> float:
    """Positive for figures that go from the x to the y axis, else negative.

    Parts count as often as figures go around them. For the area of a path that
    overlaps itself, resolve it first, with `boolean_op`.
    """
    result = ctypes.c_double()
    _native.signed_area(_native_path(path), result)
    return result.value


def bounds(path: Path) -> Rect | None:
    """Smallest box around the curves of a path. None if nothing is drawn."""
    result = _native.Rect()
    _native.bounds(_native_path(path), result)
    if result.left > result.right:
        return None
    return Rect(result.left, result.top, result.right, result.bottom)


def winding_at(path: Path, x: float, y: float) -> int:
    """How often the figures of a path go around a point.

    Positive for the same direction as in `signed_area`. Not specified for points
    on the outline.
    """
    result = ctypes.c_int32()
    _native.winding_at(_native_path(path), x, y, result)
    return result.value


def contains(
    path: Path, x: float, y: float, winding: Winding = Winding.NON_ZERO
) -> bool:
    """Whether a point is inside. Not specified for points on the outline."""
    result = ctypes.c_int32()
    _native.contains(_native_path(path), x, y, Winding(winding), result)
    return bool(result.value)
