"""Simple shapes, and adding and subtracting solids, with the same code as the app.

    import mulciber as mb

    plate = mb.solid.box(40, 20, 3)
    hole = mb.solid.cylinder(5, 10).moved(10, 0, -1)
    part.replace(plate - hole)

Lengths are in millimeters. Shapes stand on z = 0, with their middle on the z axis. A solid never changes;
what changes it returns a new one.
"""

from __future__ import annotations

import ctypes
import functools
from collections.abc import Iterable, Sequence
from typing import Any

import numpy as np

from . import PluginError, _rows
from ._library import load

__all__ = ["NotSolid", "Solid", "box", "cone", "cylinder", "sphere", "tube", "union"]

_MERGE, _SUBTRACT, _INTERSECT = range(3)
# The numbers of PrimitiveShape in src/core/geometry/primitives.h.
_BOX, _CYLINDER, _CONE, _SPHERE, _TUBE = 0, 1, 2, 4, 9
_NOT_SOLID = 1


class NotSolid(PluginError):
    """A mesh has gaps or faults, so nobody can say what is inside of it."""

    def __init__(self, text: str = "This needs a closed mesh without faults. Repair it first."):
        super().__init__(text)


@functools.cache
def _library() -> ctypes.CDLL:
    library = load("_solid")
    pointer, count = ctypes.c_void_p, ctypes.c_uint64
    for name, result, arguments in (
            ("make", pointer, [pointer, count, pointer, count]),
            ("shape", pointer, [ctypes.c_int32, pointer, ctypes.c_double, ctypes.c_int32]),
            ("combine", ctypes.c_int32, [pointer, count, ctypes.c_int32, pointer]),
            ("split", ctypes.c_int32, [pointer, pointer, pointer, pointer]),
            ("volume", ctypes.c_double, [pointer]),
            ("size", None, [pointer, pointer]),
            ("read", None, [pointer, pointer, pointer]),
            ("free", None, [pointer])):
        function = getattr(library, f"mulciber_solid_{name}")
        function.restype = result
        function.argtypes = arguments
    return library


class _Handle:
    """A mesh of the library, which is deleted together with this."""

    def __init__(self, pointer: int | None):
        self.pointer = pointer

    @property
    def _as_parameter_(self) -> ctypes.c_void_p:
        """Lets a function of the library take this itself, which keeps the mesh until it returns."""
        return ctypes.c_void_p(self.pointer)

    def __del__(self) -> None:
        if self.pointer:
            _library().mulciber_solid_free(self.pointer)

    def read(self) -> Solid:
        if not self.pointer:
            return Solid([], [])
        size = np.zeros(2, np.uint64)
        _library().mulciber_solid_size(self, size.ctypes.data)
        vertices = np.empty((int(size[0]), 3), np.float32)
        triangles = np.empty((int(size[1]), 3), np.uint32)
        _library().mulciber_solid_read(self, vertices.ctypes.data, triangles.ctypes.data)
        return Solid(vertices, triangles)


def _check(status: int) -> None:
    if status == _NOT_SOLID:
        raise NotSolid
    if status != 0:
        raise PluginError("These solids can't be combined. They may have too many triangles.")


class Solid:
    """A closed mesh. Whether it really is closed shows when it is combined with another."""

    def __init__(self, vertices: Any, triangles: Any):
        self.vertices = _rows(vertices, 3, np.float32, "vertices")
        self.triangles = _rows(triangles, 3, np.uint32, "triangles")

    @property
    def is_empty(self) -> bool:
        return len(self.triangles) == 0

    @property
    def bounds(self) -> tuple[np.ndarray, np.ndarray]:
        """The lowest and the highest x, y and z."""
        return self.vertices.min(axis=0), self.vertices.max(axis=0)

    @property
    def volume(self) -> float:
        """In cubic millimeters."""
        if self.is_empty:
            return 0.0
        volume = _library().mulciber_solid_volume(self._handle())
        if volume < 0:
            raise NotSolid
        return volume

    def moved(self, x: float = 0, y: float = 0, z: float = 0) -> Solid:
        return Solid(self.vertices + np.array([x, y, z], np.float64), self.triangles)

    def rotated(self, axis: str | Sequence[float], degrees: float) -> Solid:
        """Turned around an axis through the origin: "x", "y", "z" or a direction."""
        if isinstance(axis, str):
            if axis not in ("x", "y", "z"):
                raise ValueError("the axis must be x, y, z or a direction")
            axis = np.eye(3)["xyz".index(axis)]
        direction = np.asarray(axis, np.float64)
        length = np.linalg.norm(direction)
        if direction.shape != (3,) or not length > 0:
            raise ValueError("the axis must be x, y, z or a direction")
        x, y, z = direction / length
        cross = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
        angle = np.radians(degrees)
        matrix = np.eye(3) + np.sin(angle) * cross + (1 - np.cos(angle)) * cross @ cross
        return Solid(self.vertices @ matrix.T, self.triangles)

    def scaled(self, x: float, y: float | None = None, z: float | None = None) -> Solid:
        """By one factor, or by one for each axis. A negative one mirrors."""
        factors = np.array([x, x if y is None else y, x if z is None else z], np.float64)
        return self.transformed(np.column_stack([np.diag(factors), np.zeros(3)]))

    def transformed(self, transform: Any) -> Solid:
        """Each point after a matrix with 3 or 4 rows of 4 numbers."""
        matrix = np.asarray(transform, np.float64)
        if matrix.shape not in ((3, 4), (4, 4)):
            raise ValueError("the matrix needs 3 or 4 rows of 4 numbers")
        is_mirrored = np.linalg.det(matrix[:3, :3]) < 0
        triangles = self.triangles[:, [0, 2, 1]] if is_mirrored else self.triangles
        return Solid(self.vertices @ matrix[:3, :3].T + matrix[:3, 3], triangles)

    def split(self, point: Sequence[float], normal: Sequence[float]) -> tuple[Solid, Solid]:
        """Cuts it along a plane. The first half is the one that the normal points to."""
        places = np.array([point, normal], np.float64)
        if places.shape != (2, 3) or not np.isfinite(places).all() or not places[1].any():
            raise ValueError("a plane needs a point and a direction")
        if self.is_empty:
            return self, self
        results = (ctypes.c_void_p * 2)()
        status = _library().mulciber_solid_split(self._handle(), places[0].ctypes.data,
                                                 places[1].ctypes.data, results)
        _check(status)
        above, below = _Handle(results[0]), _Handle(results[1])
        return above.read(), below.read()

    def __add__(self, other: Solid) -> Solid:
        return union([self, other])

    def __sub__(self, other: Solid | Iterable[Solid]) -> Solid:
        """Without another solid, or without all in a list, which is faster than one by one."""
        others = [other] if isinstance(other, Solid) else list(other)
        return _combine([self, *others], _SUBTRACT)

    def __and__(self, other: Solid) -> Solid:
        return _combine([self, other], _INTERSECT)

    def _handle(self) -> _Handle:
        # Kept in variables, so that the arrays live long enough.
        vertices = np.ascontiguousarray(self.vertices)
        triangles = np.ascontiguousarray(self.triangles)
        handle = _Handle(_library().mulciber_solid_make(
            vertices.ctypes.data, len(vertices), triangles.ctypes.data, len(triangles)))
        if not handle.pointer:
            raise ValueError("the mesh has a number that isn't finite, or a vertex that doesn't exist")
        return handle


def _combine(solids: list[Solid], operation: int) -> Solid:
    if operation == _INTERSECT and any(solid.is_empty for solid in solids):
        return Solid([], [])
    if operation == _SUBTRACT and solids[0].is_empty:
        return solids[0]
    handles = [solid._handle() for solid in solids if not solid.is_empty]
    if not handles:
        return Solid([], [])
    pointers = (ctypes.c_void_p * len(handles))(*(handle.pointer for handle in handles))
    result = ctypes.c_void_p()
    status = _library().mulciber_solid_combine(pointers, len(handles), operation,
                                               ctypes.byref(result))
    _check(status)
    return _Handle(result.value).read()


def union(solids: Iterable[Solid]) -> Solid:
    """All of them as one. Faster than adding one after the other."""
    return _combine(list(solids), _MERGE)


def _shape(kind: int, size: Sequence[float], sides: int = 0, wall: float = 0) -> Solid:
    lengths = np.array(size, np.float64)
    if not (np.isfinite(lengths).all() and (lengths > 0).all() and np.isfinite(wall)):
        raise ValueError("lengths must be more than 0")
    handle = _Handle(_library().mulciber_solid_shape(kind, lengths.ctypes.data, wall, sides))
    return handle.read()


def box(x: float, y: float, z: float) -> Solid:
    return _shape(_BOX, (x, y, z))


def cylinder(diameter: float, height: float, sides: int = 64) -> Solid:
    return _shape(_CYLINDER, (diameter, diameter, height), sides)


def cone(diameter: float, height: float, sides: int = 64) -> Solid:
    return _shape(_CONE, (diameter, diameter, height), sides)


def sphere(diameter: float, sides: int = 64) -> Solid:
    return _shape(_SPHERE, (diameter, diameter, diameter), sides)


def tube(diameter: float, height: float, wall: float, sides: int = 64) -> Solid:
    """`diameter` is the outer one."""
    return _shape(_TUBE, (diameter, diameter, height), sides, wall)
