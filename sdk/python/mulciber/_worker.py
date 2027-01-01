"""Runs one import or export of one Python plugin, as src/worker/main.cc does for the others.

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
from typing import Any, BinaryIO, NoReturn

import mulciber
import numpy as np

EXIT_CANCELED = 41
STATUS_FAILED = 1
STATUS_OUT_OF_MEMORY = 5
STATUS_CANCELED = 6
NOT_MINE = 0
OBJECT = 3
PART = 5
DONE = 10
# A MessageHeader: the kind, nothing, and the length.
MESSAGE = struct.Struct("=IIQ")


class AppIsGone(BaseException):
    """Nobody reads or writes the other end any more."""


def load_native() -> ctypes.CDLL:
    """What Python can't do well itself: watch memory and input while a plugin is busy."""
    here = pathlib.Path(__file__).resolve().parent
    if sys.platform == "win32":
        # The app's folder has the C++ runtime that the library needs.
        os.add_dll_directory(str(pathlib.Path(sys.prefix).parent))
        name = "_native.dll"
    else:
        name = "_native.dylib" if sys.platform == "darwin" else "_native.so"
    library = ctypes.CDLL(str(here / name))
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


def read_model(source: BinaryIO) -> mulciber.Model:
    def read_array(shape: tuple[int, ...], kind: Any) -> np.ndarray:
        array = np.empty(shape, kind)
        if array.size:
            read_exactly(source, array.reshape(-1))
        array.flags.writeable = False
        return array

    model = mulciber.Model()
    while True:
        kind, _, length = MESSAGE.unpack(read_bytes(source, MESSAGE.size))
        if kind == DONE:
            return model
        if kind == OBJECT:
            model.objects.append(mulciber.ModelObject(read_bytes(source, length).decode()))
            continue
        header = np.frombuffer(read_bytes(source, mulciber.PART_HEADER.itemsize),
                               mulciber.PART_HEADER)[0]
        name = read_bytes(source, int(header["name_length"])).decode()
        triangle_count = int(header["triangle_count"])
        vertices = read_array((int(header["vertex_count"]), 3), np.float32)
        triangles = read_array((triangle_count, 3), np.uint32)
        corners = (read_array((triangle_count, 3, 4), np.uint8)
                   if header["has_corner_colors"] else None)
        color = tuple(header["color"].tolist()) if header["has_color"] else None
        model.objects[int(header["object"])].parts.append(
            mulciber.ModelPart(name, vertices, triangles, color, corners))


def run_import(host: Host, entry: pathlib.Path, path: pathlib.Path, extension: str,
               lowest_score: int) -> bool:
    """False if it isn't a file for this plugin."""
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
    action, entry_text, file_text, extension, lowest_score, memory_limit, _ = (
        field.decode() for field in fields)
    native = load_native()
    native.mulciber_watch_memory(int(memory_limit))
    host = Host(output, native)
    entry = pathlib.Path(entry_text)
    status = 0
    message = ""
    try:
        is_export = action == "export"
        model = read_model(source) if is_export else None
        native.mulciber_watch_input()
        if model is not None:
            load_plugin(entry)
            if mulciber._Registered.exporter is None:
                raise mulciber.PluginError("The plugin has no function with @mulciber.exporter.")
            mulciber._Registered.exporter(mulciber.ExportFile(host, file_text, extension), model,
                                          mulciber.Job(host))
        elif not run_import(host, entry, pathlib.Path(file_text), extension, int(lowest_score)):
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
