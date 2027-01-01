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


@mb.tool
def check(selection, settings, job):
    job.warn(json.dumps(vars(settings)))
    job.warn(json.dumps({
        "filaments": selection.filaments, "selected": [part.name for part in selection.parts],
        "objects": [[item.name, [[part.name, part.role, part.filament, part.bounds[0].tolist(),
                                  part.bounds[1].tolist()] for part in item.parts]]
                    for item in selection.objects]}))


@mb.tool
def act(selection, settings, job):
    action = settings.action
    misbehave(action, job)
    if action == "add":
        new = selection.add_object("New é")
        new.add_part(CORNERS, FACES, name="Corner", color=(1, 2, 3))
        selection.add_object().add_part(mb.solid.box(10, 20, 30).moved(50))
    elif action == "drill":
        part = selection.parts[0]
        middle = (part.bounds[0] + part.bounds[1]) / 2
        part.replace(part.solid - mb.solid.cylinder(2, 100).moved(middle[0], middle[1], -50))
    elif action == "paint top":
        part = selection.parts[0]
        normals = np.cross(*(part.vertices[part.triangles[:, k]] - part.vertices[part.triangles[:, 0]]
                             for k in (1, 2)))
        part.paint(np.where(normals[:, 2] > 0, 2, 0))
    elif action == "remove everything":
        for part in selection.parts:
            part.remove()
    elif action == "empty":
        for part in selection.parts:
            part.replace(part.solid - part.solid)
    elif action == "no filament":
        selection.parts[0].paint(np.full(len(selection.parts[0].triangles), 9))
    elif action == "open mesh":
        part = selection.parts[0]
        part.replace(mb.solid.Solid(part.vertices, part.triangles[1:]) - mb.solid.box(1, 1, 1))
    elif action == "many":
        while True:
            selection.add_object()
    elif action == "solids":
        solids(job)


def solids(job):
    """Says what the app's geometry gives."""
    cube = mb.solid.box(10, 10, 10)
    half = cube.moved(5)
    above, below = cube.split((0, 0, 4), (0, 0, 2))
    empty = cube & cube.moved(100)
    shapes = [mb.solid.cylinder(10, 5), mb.solid.cone(10, 5), mb.solid.sphere(10), mb.solid.tube(10, 5, 1)]
    problems = []
    for wrong in (lambda: mb.solid.box(0, 1, 1), lambda: mb.solid.box(float("nan"), 1, 1),
                  lambda: cube.rotated("w", 1), lambda: cube.split((0, 0, 0), (0, 0, 0)),
                  lambda: cube - mb.solid.Solid([[0, 0, float("inf")]] * 3, [[0, 1, 2]]),
                  lambda: cube - mb.solid.Solid(CORNERS, FACES + 9)):
        try:
            wrong()
            problems.append("nothing")
        except ValueError as error:
            problems.append(str(error))
    job.warn(json.dumps({
        "sum": (cube + half).volume, "difference": (cube - half).volume, "common": (cube & half).volume,
        "several": (cube - [half, cube.moved(-5)]).volume,
        "above": above.volume, "below": below.volume, "empty": [empty.is_empty, empty.volume],
        "mirrored": (cube.scaled(-1, 1, 2) + half).volume,
        "turned": [round(float(x), 4) for x in cube.moved(5).rotated("z", 90).bounds[1]],
        "shapes": [shape.volume for shape in shapes], "problems": problems}))
