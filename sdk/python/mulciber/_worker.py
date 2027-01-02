"""Runs one import, export or tool of one Python plugin, as src/worker/main.cc does for the others.

Started by the app with `python -I -B -X utf8 -m mulciber._worker`. See src/plugins/worker_protocol.h.
"""

from __future__ import annotations

import ctypes
import importlib
import io
import json
import os
import pathlib
import struct
import sys
import traceback
import types
from collections.abc import Iterator
from typing import Any, BinaryIO, NoReturn

import mulciber
import numpy as np
from mulciber._library import load

EXIT_CANCELED = 41
STATUS_FAILED = 1
STATUS_OUT_OF_MEMORY = 5
STATUS_CANCELED = 6
NOT_MINE = 0
OBJECT = 3
PART = 5
DONE = 10
FILAMENT = 11
# A MessageHeader: the kind, nothing, and the length.
MESSAGE = struct.Struct("=IIQ")


class AppIsGone(BaseException):
    """Nobody reads or writes the other end any more."""


def load_native() -> ctypes.CDLL:
    """What Python can't do well itself: watch memory and input while a plugin is busy."""
    library = load("_native")
    library.mulciber_watch_memory.argtypes = [ctypes.c_uint64]
    library.mulciber_watch_memory.restype = None
    library.mulciber_watch_input.argtypes = []
    library.mulciber_watch_input.restype = None
    library.mulciber_is_canceled.argtypes = []
    library.mulciber_is_canceled.restype = ctypes.c_int32
    return library


def take_output() -> BinaryIO:
    """What a plugin prints must not get between the messages, so it goes to the error output."""
    sys.stdout.flush()
    data = os.dup(1)
    os.dup2(2, 1)
    return open(data, "wb", buffering=1 << 20)


def read_exactly(source: BinaryIO, buffer: Any) -> None:
    view = memoryview(buffer).cast("B") if len(buffer) else memoryview(b"")
    while len(view):
        count = source.readinto(view)
        if not count:
            raise AppIsGone
        view = view[count:]


def read_bytes(source: BinaryIO, length: int) -> bytes:
    buffer = bytearray(length)
    read_exactly(source, buffer)
    return bytes(buffer)


class Host:
    """The app, as the module `mulciber` sees it."""

    def __init__(self, output: BinaryIO, native: ctypes.CDLL):
        self._output = output
        self._native = native

    def send(self, kind: int, *pieces: Any) -> None:
        # Arrays go out as they are, without a copy if possible.
        pieces = tuple(np.ascontiguousarray(piece).reshape(-1).view(np.uint8)
                       if isinstance(piece, np.ndarray) else piece for piece in pieces)
        try:
            self._output.write(MESSAGE.pack(kind, 0, sum(map(len, pieces))))
            for piece in pieces:
                self._output.write(piece)
        except OSError:
            raise AppIsGone from None

    def flush(self) -> None:
        try:
            self._output.flush()
        except OSError:
            raise AppIsGone from None

    def is_canceled(self) -> bool:
        return self._native.mulciber_is_canceled() != 0


def describe(error: BaseException, package: pathlib.Path) -> str:
    """For the user, and for whoever writes the plugin: what and where."""
    text = f"{type(error).__name__}: {error}" if str(error) else type(error).__name__
    if isinstance(error, SyntaxError):
        return f"{text} ({pathlib.Path(error.filename or '').name})"
    for frame in reversed(traceback.extract_tb(error.__traceback__)):
        path = pathlib.Path(frame.filename)
        if path.is_relative_to(package):
            return f"{text} ({path.name}, line {frame.lineno})"
    return text


def load_plugin(entry: pathlib.Path) -> None:
    """Runs its __init__.py, which marks its functions."""
    package = entry.parent
    # Last, so that a plugin can't get in the way of Python's own modules.
    sys.path.append(str(package.parent))
    module = importlib.import_module(package.name)
    if pathlib.Path(module.__file__ or "").parent != package:
        raise ImportError(f"Python has a module with the name {package.name}")


def stays_inside(name: str) -> bool:
    """Whether the name can't lead out of a folder, on any system."""
    return (bool(name) and name[0] not in "/\\" and ":" not in name and "\0" not in name
            and ".." not in name.replace("\\", "/").split("/"))


def has_extension(entry: pathlib.Path, extension: str) -> bool:
    """Whether plugin.json lists it."""
    manifest = json.loads((entry.parents[2] / "plugin.json").read_text("utf-8"))
    return any(extension == str(listed).lower()
               for listed_format in manifest.get("formats", [])
               for listed in listed_format.get("extensions", []))


class Parts:
    """Reads what the app sends for an export or a tool."""

    def __init__(self, source: BinaryIO):
        self._source = source

    def messages(self) -> Iterator[tuple[int, Any]]:
        """Each message with its text, its color, or the header and the mesh of a part."""
        while True:
            kind, _, length = MESSAGE.unpack(read_bytes(self._source, MESSAGE.size))
            if kind == DONE:
                return
            if kind == OBJECT:
                yield kind, read_bytes(self._source, length).decode()
            elif kind == FILAMENT:
                yield kind, tuple(read_bytes(self._source, length))
            else:
                yield kind, self._read_part()

    def _read_part(self) -> tuple[Any, ...]:
        header = np.frombuffer(read_bytes(self._source, mulciber.PART_HEADER.itemsize),
                               mulciber.PART_HEADER)[0]
        name = read_bytes(self._source, int(header["name_length"])).decode()
        triangle_count = int(header["triangle_count"])
        vertices = self._read_array((int(header["vertex_count"]), 3), np.float32)
        triangles = self._read_array((triangle_count, 3), np.uint32)
        corners = (self._read_array((triangle_count, 3, 4), np.uint8)
                   if header["has_corner_colors"] else None)
        color = tuple(header["color"].tolist()) if header["has_color"] else None
        return header, name, vertices, triangles, color, corners

    def _read_array(self, shape: tuple[int, ...], kind: Any) -> np.ndarray:
        array = np.empty(shape, kind)
        if array.size:
            read_exactly(self._source, array.reshape(-1))
        array.flags.writeable = False
        return array


def read_model(source: BinaryIO) -> mulciber.Model:
    model = mulciber.Model()
    for kind, content in Parts(source).messages():
        if kind == OBJECT:
            model.objects.append(mulciber.ModelObject(content))
        else:
            header, *mesh = content
            model.objects[int(header["object"])].parts.append(mulciber.ModelPart(*mesh))
    return model


def read_selection(source: BinaryIO, host: Host) -> mulciber.Selection:
    colors: list[tuple[int, int, int, int]] = []
    objects: list[mulciber.SelectedObject] = []
    filaments = mulciber._Filaments(0)
    part_count = 0
    for kind, content in Parts(source).messages():
        if kind == FILAMENT:
            colors.append(content)
            filaments = mulciber._Filaments(len(colors))
        elif kind == OBJECT:
            objects.append(mulciber.SelectedObject(host, len(objects), filaments, content))
        else:
            header, *mesh = content
            objects[int(header["object"])].parts.append(mulciber.SelectedPart(
                host, part_count, filaments, mulciber.ROLES[int(header["role"])],
                int(header["filament"]) or None, bool(header["is_selected"]), *mesh))
            part_count += 1
    selection = mulciber.Selection(host, colors)
    selection.objects.extend(objects)
    return selection


def read_settings(fields: list[str]) -> types.SimpleNamespace:
    """From three texts for each: the ID, a SettingKind and the value."""
    read = {"n": float, "i": lambda text: int(float(text)), "b": lambda text: text == "1", "s": str,
            "c": lambda text: tuple(bytes.fromhex(text.removeprefix("#"))),
            "f": lambda text: int(text) or None}
    return types.SimpleNamespace(**{name: read[kind](value) for name, kind, value in
                                    zip(fields[::3], fields[1::3], fields[2::3], strict=True)})


def run_import(host: Host, native: ctypes.CDLL, entry: pathlib.Path, path: pathlib.Path,
               extension: str, lowest_score: int) -> bool:
    """False if it isn't a file for this plugin."""
    native.mulciber_watch_input()

    def open_neighbor(name: str) -> bytes:
        largest = 1 << 30
        neighbor = path.parent / name.replace("\\", "/")
        try:
            if stays_inside(name) and neighbor.is_file() and neighbor.stat().st_size <= largest:
                return neighbor.read_bytes()
        except OSError:
            pass
        raise mulciber.CannotRead(f"{name} can't be read.")

    try:
        raw = io.FileIO(path)
        size = path.stat().st_size
    except OSError:
        raise mulciber.CannotRead from None
    with mulciber.ImportFile(raw, extension, size, open_neighbor) as file:
        load_plugin(entry)
        registered = mulciber._Registered
        if registered.importer is None:
            raise mulciber.PluginError("The plugin has no function with @mulciber.importer.")
        if registered.probe is not None:
            score = int(registered.probe(file.read(64 << 10), extension))
            file.seek(0)
        else:
            score = 50 if has_extension(entry, extension) else 0
        if score <= 0 or score < lowest_score:
            return False
        registered.importer(file, mulciber.Scene(host), mulciber.Job(host))
    return True


def run(source: BinaryIO, output: BinaryIO) -> None:
    fields = read_bytes(source, *struct.unpack("=Q", read_bytes(source, 8))).split(b"\0")
    action, entry_text, file_text, extension, lowest_score, memory_limit, *settings, _ = (
        field.decode() for field in fields)
    native = load_native()
    native.mulciber_watch_memory(int(memory_limit))
    host = Host(output, native)
    entry = pathlib.Path(entry_text)
    status = 0
    message = ""
    try:
        registered = mulciber._Registered
        job = mulciber.Job(host)
        if action == "export":
            model = read_model(source)
            native.mulciber_watch_input()
            load_plugin(entry)
            if registered.exporter is None:
                raise mulciber.PluginError("The plugin has no function with @mulciber.exporter.")
            registered.exporter(mulciber.ExportFile(host, file_text, extension), model, job)
        elif action == "tool":
            selection = read_selection(source, host)
            native.mulciber_watch_input()
            load_plugin(entry)
            if file_text not in registered.tools:
                raise mulciber.PluginError(
                    f"The plugin has no function {file_text} with @mulciber.tool.")
            registered.tools[file_text](selection, read_settings(settings), job)
        elif not run_import(host, native, entry, pathlib.Path(file_text), extension,
                            int(lowest_score)):
            host.send(NOT_MINE)
            host.flush()
            return
    except AppIsGone:
        raise
    except mulciber.Canceled:
        status = STATUS_CANCELED
    except mulciber.PluginError as error:
        status = error.status
        message = str(error)
    except MemoryError:
        status = STATUS_OUT_OF_MEMORY
    except BaseException as error:  # Also SystemExit, which a plugin has no reason to raise.
        traceback.print_exc()
        status = STATUS_FAILED
        message = describe(error, entry.parent)
    host.send(DONE, status.to_bytes(4, sys.byteorder), message.encode(errors="replace"))
    host.flush()


def main() -> NoReturn:
    try:
        # Not sys.stdin, which a plugin could read.
        run(open(0, "rb", buffering=1 << 20, closefd=False), take_output())
    except (AppIsGone, ValueError, OSError):
        os._exit(EXIT_CANCELED)
    # At once, without waiting for threads that a plugin started.
    os._exit(0)


if __name__ == "__main__":
    main()
