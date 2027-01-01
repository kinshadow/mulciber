"""Does what the file says, or for an export, what the name of the file says."""

import ctypes
import faulthandler
import json
import os
import sys
import threading
import time

import mulciber as mb
import numpy as np

CORNERS = np.array([[0, 0, 0], [10, 0, 0], [0, 10, 0], [0, 0, 10]])
FACES = np.array([[0, 2, 1], [0, 1, 3], [1, 2, 3], [0, 3, 2]])


def grow():
    everything = []
    while True:
        everything.append(np.ones(4 << 20))


def misbehave(action, job):
    if action == "crash":
        os.abort()
    elif action == "bad pointer":
        faulthandler._sigsegv()
    elif action == "exit":
        sys.exit(0)
    elif action == "raise":
        raise ValueError("twelve is\x1b too\nmuch")
    elif action == "raise deep":
        np.zeros(3).reshape(2, 2)
    elif action == "unsupported":
        raise mb.Unsupported("It is from the future.")
    elif action == "cannot read":
        raise mb.CannotRead
    elif action == "out of memory":
        raise MemoryError
    elif action == "grow":
        grow()
    elif action == "hang":
        job.progress(0.1)
        time.sleep(600)
    elif action == "hang without letting go":
        # No other Python code can run during this.
        if sys.platform == "win32":
            ctypes.PyDLL("kernel32").Sleep(600_000)
        else:
            ctypes.PyDLL(None).usleep(600_000_000)
    elif action == "wait politely":
        try:
            while True:
                try:
                    job.progress(0.1)
                except Exception:
                    pass
                time.sleep(0.01)
        finally:
            job.warn("cleaned up")
    elif action == "leave a thread":
        threading.Thread(target=time.sleep, args=(600,)).start()
    elif action == "print":
        print("x" * 100_000, flush=True)
        os.write(1, b"y" * 100_000)
        print("z" * 100_000, file=sys.stderr)


@mb.importer
def read(file, scene, job):
    action = file.text().removeprefix("bad ")
    misbehave(action, job)
    vertices, triangles = CORNERS, FACES
    options = {}
    if action == "missing vertex":
        triangles = FACES + 1
    elif action == "negative vertex":
        triangles = FACES - 1
    elif action == "flat list":
        vertices = CORNERS.ravel()
    elif action == "fractions":
        triangles = FACES * 1.0
    elif action == "late up":
        scene.add_object().add_part(vertices, triangles)
        scene.set_up("y")
    elif action == "neighbor":
        data = file.neighbor("neighbor é.txt")
        job.warn(data.decode())
        for name in ("../plugins/stl/plugin.json", "/etc/passwd", "a/../../x", "missing"):
            try:
                file.neighbor(name)
                job.warn("read " + name)
            except mb.CannotRead as error:
                job.warn(str(error))
    elif action == "environment":
        job.warn(json.dumps({"path": sys.path, "program": sys.executable,
                             "flags": [sys.flags.isolated, sys.flags.utf8_mode],
                             "bytecode": sys.dont_write_bytecode}))
    elif action == "everything":
        scene.set_unit(25.4)
        scene.set_up("y")
        options = {"name": "Part é", "color": (1, 2, 3),
                   "corner_colors": np.arange(36).reshape(4, 3, 3)}
    new = scene.add_object("Object é" if action == "everything" else "")
    new.add_part(vertices, triangles, **options)
    if action == "everything":
        new.add_copy(np.eye(4))
        new.add_copy([[1, 0, 0, 100], [0, 1, 0, 0], [0, 0, 1, 0]])
    job.progress(1)


@mb.exporter
def write(file, model, job):
    misbehave(file.name.replace("_", " "), job)
    for part in model.parts:
        if part.vertices.flags.writeable or part.triangles.flags.writeable:
            raise ValueError("these belong to the app")
    table = np.zeros(2, [("number", "<u2"), ("position", "<f4", 3)])
    file.write(table)
    file.write(np.arange(6, dtype=np.uint8).reshape(2, 3)[:, ::2])
    file.write(b"")
    file.write_companion("txt", json.dumps([
        {"name": item.name,
         "parts": [[part.name, part.vertices.tolist(), part.triangles.tolist(), part.color,
                    None if part.corner_colors is None else part.corner_colors.tolist()]
                   for part in item.parts]} for item in model.objects]))
