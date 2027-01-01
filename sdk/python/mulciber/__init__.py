"""What a Python plugin for Mulciber uses. Licensed under Apache-2.0, like the app.

Version 0: anything may change until version 1.0.

    import mulciber as mb

    @mb.importer
    def read(file, scene, job):
        part = scene.add_object("Name").add_part(vertices, triangles)

    @mb.exporter
    def write(file, model, job):
        for part in model.parts:
            file.write(...)

Meshes are NumPy arrays: vertices with 3 numbers each, in millimeters and with z up, and triangles
with the numbers of 3 vertices each, counterclockwise when seen from outside. Colors are red, green,
blue and, if needed, alpha, from 0 to 255.

A plugin runs in a program of its own, so an error in it can't harm the app. What it prints goes
nowhere the user sees. Say what went wrong with an exception, such as Damaged("The list ends early.").
"""

from __future__ import annotations

import io
from collections.abc import Callable, Sequence
from typing import Any, Protocol

import numpy as np

__all__ = [
    "Canceled", "CannotRead", "Damaged", "ExportFile", "ImportFile", "Job", "Model", "ModelObject",
    "ModelPart", "PluginError", "Scene", "SceneObject", "Unsupported", "exporter", "importer",
]


class PluginError(Exception):
    """Ends the import or export. The user sees its text."""

    status = 1


class Damaged(PluginError):
    """The file isn't what it should be."""

    status = 2


class Unsupported(PluginError):
    """The file is fine, but the plugin can't read it."""

    status = 3


class CannotRead(PluginError):
    """The file, or one that it needs, can't be read."""

    status = 4


class Canceled(BaseException):
    """The user canceled. Comes from Job.progress(). Don't catch it, except to clean up.

    Not an Exception, so that `except Exception` doesn't stop it.
    """


class Host(Protocol):
    """How this module reaches the app. Not for plugins."""

    def send(self, kind: int, *pieces: Any) -> None: ...
    def flush(self) -> None: ...
    def is_canceled(self) -> bool: ...


# The kinds of messages to the app. See src/plugins/worker_protocol.h.
_UNIT, _UP, _OBJECT, _COPY, _PART, _PROGRESS, _WARNING, _WRITE, _COMPANION = range(1, 10)
_UPS = ("z", "y", "x", "-z", "-y", "-x")
_MAX_COUNT = 2**32 - 1

PART_HEADER = np.dtype([
    ("object", "u4"), ("has_color", "u1"), ("has_corner_colors", "u1"), ("unused", "u1", 2),
    ("color", "u1", 4), ("name_length", "u4"), ("vertex_count", "u8"), ("triangle_count", "u8"),
])


def _rows(values: Any, columns: int, kind: type, what: str) -> np.ndarray:
    """An array with so many columns, as the app stores it."""
    array = np.asarray(values)
    if array.size == 0:
        return np.empty((0, columns), kind)
    if array.ndim != 2 or array.shape[1] != columns:
        raise ValueError(f"{what} need {columns} numbers each")
    if kind is not np.float32:
        if array.dtype.kind not in "iub":
            raise TypeError(f"{what} must be whole numbers")
        limits = np.iinfo(kind)
        if array.dtype != kind and (array.min() < limits.min or array.max() > limits.max):
            raise ValueError(f"{what} have a number that is too small or too large")
    return np.ascontiguousarray(array, dtype=kind)


def _color(values: Any) -> np.ndarray:
    color = np.append(np.asarray(values), 255)[:4] if len(values) == 3 else values
    return _rows([color], 4, np.uint8, "colors")[0]


class Job:
    """What is running now."""

    def __init__(self, host: Host):
        self._host = host

    def progress(self, fraction: float) -> None:
        """Tells how far it is, from 0 to 1. Call it a few times a second, so that canceling works."""
        self._host.send(_PROGRESS, np.float64(fraction).tobytes())
        self._host.flush()
        if self._host.is_canceled():
            raise Canceled

    def warn(self, text: str) -> None:
        """Something that the user should know, although it was read or written."""
        self._host.send(_WARNING, text.encode())


class ImportFile(io.BufferedReader):
    """The file to read. It can be used like any file that was opened with mode "rb"."""

    def __init__(self, raw: io.RawIOBase, extension: str, size: int,
                 open_neighbor: Callable[[str], bytes]):
        super().__init__(raw)
        self.extension = extension  # In lower case and without the dot. May be empty.
        self.size = size  # In bytes.
        self._open_neighbor = open_neighbor

    def text(self, encoding: str = "utf-8", errors: str = "replace") -> str:
        """All of it, as text."""
        self.seek(0)
        return self.read().decode(encoding, errors)

    def neighbor(self, name: str) -> bytes:
        """A file beside this one, such as its materials. Raises CannotRead.

        Names that lead out of the folder are refused.
        """
        return self._open_neighbor(name)


class SceneObject:
    """An object that is being imported."""

    def __init__(self, scene: Scene, number: int):
        self._scene = scene
        self._number = number

    def add_part(self, vertices: Any, triangles: Any, *, name: str = "",
                 color: Sequence[int] | None = None, corner_colors: Any = None) -> None:
        """Adds a mesh.

        `corner_colors` has a color for each corner of each triangle, with the shape (triangles, 3, 3)
        or (triangles, 3, 4). A triangle whose corners all have an alpha of 0 gets `color`.
        """
        points = _rows(vertices, 3, np.float32, "vertices")
        faces = _rows(triangles, 3, np.uint32, "triangles")
        if max(len(points), len(faces)) > _MAX_COUNT:
            raise ValueError("the mesh is too large")
        if len(faces) and faces.max() >= len(points):
            raise ValueError("a triangle has a vertex that doesn't exist")
        header = np.zeros((), PART_HEADER)
        header["object"] = self._number
        header["vertex_count"] = len(points)
        header["triangle_count"] = len(faces)
        if color is not None:
            header["has_color"] = 1
            header["color"] = _color(color)
        corners: Any = b""
        if corner_colors is not None:
            corners = np.asarray(corner_colors)
            if corners.ndim != 3 or corners.shape[:2] != (len(faces), 3):
                raise ValueError("corner_colors need a color for each corner of each triangle")
            corners = corners.reshape(-1, corners.shape[2])
            if corners.shape[1] == 3:
                corners = np.column_stack([corners, np.full(len(corners), 255)])
            corners = _rows(corners, 4, np.uint8, "corner_colors")
            header["has_corner_colors"] = 1
        text = name.encode()
        header["name_length"] = len(text)
        self._scene._has_geometry = True
        self._scene._host.send(_PART, header.tobytes(), text, points, faces, corners)

    def add_copy(self, transform: Any) -> None:
        """Shows the object at one more place, without storing its meshes again.

        `transform` is a matrix with 3 or 4 rows of 4 numbers, which turns a point of the object into
        one of the copy. It may also be mirrored.
        """
        matrix = np.asarray(transform, np.float64)
        if matrix.shape not in ((3, 4), (4, 4)):
            raise ValueError("the matrix needs 3 or 4 rows of 4 numbers")
        self._scene._has_geometry = True
        self._scene._host.send(_COPY, np.uint64(self._number).tobytes(),
                               np.ascontiguousarray(matrix[:3]))


class Scene:
    """What an import fills."""

    def __init__(self, host: Host):
        self._host = host
        self._count = 0
        self._has_geometry = False

    def set_unit(self, millimeters: float) -> None:
        """How many millimeters a unit is. Call it only if the file says so."""
        self._host.send(_UNIT, np.float64(millimeters).tobytes())

    def set_up(self, axis: str) -> None:
        """What points up in the file: "z", "y", "x", "-z", "-y" or "-x". Call it before add_part()."""
        if axis not in _UPS:
            raise ValueError(f"the axis must be one of {', '.join(_UPS)}")
        if self._has_geometry:
            raise ValueError("call set_up() before add_part()")
        self._host.send(_UP, np.int32(_UPS.index(axis)).tobytes())

    def add_object(self, name: str = "") -> SceneObject:
        """Starts an object. Without a name, it gets that of the file."""
        self._host.send(_OBJECT, name.encode())
        self._count += 1
        return SceneObject(self, self._count - 1)


class ModelPart:
    """A part to export. The arrays can't be changed; copy them first."""

    def __init__(self, name: str, vertices: np.ndarray, triangles: np.ndarray,
                 color: tuple[int, int, int, int] | None, corner_colors: np.ndarray | None):
        self.name = name
        self.vertices = vertices  # Where they are in the world, in millimeters.
        self.triangles = triangles
        self.color = color
        # For each corner of each triangle. Those of a triangle with `color` all have an alpha of 0.
        self.corner_colors = corner_colors


class ModelObject:
    """An object to export."""

    def __init__(self, name: str):
        self.name = name
        self.parts: list[ModelPart] = []


class Model:
    """What an export writes."""

    def __init__(self) -> None:
        self.objects: list[ModelObject] = []

    @property
    def parts(self) -> list[ModelPart]:
        """Those of all objects."""
        return [part for model_object in self.objects for part in model_object.parts]


class ExportFile:
    """The file to write. It appears only if the export succeeds."""

    def __init__(self, host: Host, name: str, extension: str):
        self._host = host
        self.name = name  # Without folder and extension.
        self.extension = extension  # In lower case and without the dot.

    def write(self, data: bytes | str | np.ndarray) -> None:
        """Adds to its end. Text becomes UTF-8."""
        self._host.send(_WRITE, data.encode() if isinstance(data, str) else data)

    def write_companion(self, extension: str, data: bytes | str | np.ndarray) -> None:
        """The same for a second file with the same name and this extension, such as "mtl".

        Only those that plugin.json lists as companions of the format are accepted.
        """
        self._host.send(_COMPANION, extension.encode() + b"\0",
                        data.encode() if isinstance(data, str) else data)


Importer = Callable[[ImportFile, Scene, Job], None]
Exporter = Callable[[ExportFile, Model, Job], None]
# Gets the first bytes of the file, at most 64 KiB, and its extension in lower case.
Probe = Callable[[bytes, str], int]


class _Registered:
    importer: Importer | None = None
    probe: Probe | None = None
    exporter: Exporter | None = None


def importer(function: Importer | None = None, *, probe: Probe | None = None) -> Any:
    """Marks the function that reads a file.

    `probe` tells from 0 (not a file for this plugin) to 100 (certain). It should go by contents first.
    Without it, the extension decides.
    """
    def mark(read: Importer) -> Importer:
        _Registered.importer = read
        _Registered.probe = probe
        return read
    return mark(function) if function is not None else mark


def exporter(function: Exporter) -> Exporter:
    """Marks the function that writes a file."""
    _Registered.exporter = function
    return function
