# flbool

Boolean operations on 2D paths made of lines, quadratic and cubic Béziers. Curves stay
curves. These are the Python bindings of the C++ library
[flbool](https://github.com/mbfraga/flbool), without other dependencies.

It is at an early stage (0.1), and the API may still change.

```python
import flbool
from flbool import Operator, Path

square = Path.polygon([(0, 0), (20, 0), (20, 20), (0, 20)])
drop = Path().move_to(10, 10).quad_to(40, 10, 30, 30).close()

result = flbool.boolean_op([square, drop], Operator.INTERSECTION)
for command, coords in result:
    print(command.name, coords)

print(flbool.signed_area(result), flbool.bounds(result))
```

| Function | |
| --- | --- |
| `boolean_op` | Union, intersection, exclusion and both differences, or resolves a single path |
| `clip_lines` | Parts of lines and curves that are inside or outside of a shape |
| `has_area` | Whether a result would be empty: do shapes overlap, contain each other, or are they the same? |
| `signed_area`, `bounds` | Of a path as it is drawn |
| `contains`, `winding_at` | Of a point |

`boolean_op_with_sources` and `clip_lines_with_sources` also tell which part of which
curve each segment comes from.

The default tolerances are meant for units of about a pixel. For anything else, pass
`Options().with_pixel_tolerance(pixel_size)`.

## NumPy

It is not needed, but works in both directions:

```python
path = Path(cmds, points)  # Commands as uint8, points as float64 of any shape
points = numpy.asarray(path.coords).reshape(-1, 2)  # Not a copy
```

Nothing can be added to a path while an array uses its memory.

## Building

Needs a C++20 compiler. pip downloads CMake and Ninja if they are not installed. In the
root of the repository:

```sh
pip install .
python -m unittest discover bindings/python/tests
```

Install it again after every change. With an editable install, `pip install -e .`, that
is only needed after changes of the C++ code.

## License

LGPLv3
