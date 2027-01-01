"""An example of a plugin in Python. Reads terrain as a solid that can be printed, and writes OFF files.

To use it, pack this folder's contents as a .zip, and change the extension to .mulciberplugin.
"""

import io

import mulciber as mb
import numpy as np

WIDTH = 150.0  # Of the longer side, in millimeters.
FLOOR = 2.0  # Below the lowest point.
LARGEST = 1000  # Points along a side.
# Each has one number, except for the last, which may be missing.
HEADER = {"ncols", "nrows", "xllcorner", "yllcorner", "xllcenter", "yllcenter", "cellsize",
          "nodata_value"}


def probe(head, extension):
    """Goes by the first word of an ASCII grid."""
    return 90 if head[:5].lower() == b"ncols" else 0


def read_grid(file):
    """The heights, with the south first, and the distance between them."""
    lines = file.text().splitlines()
    header = {}
    while lines and lines[0].split()[:1] and lines[0].split()[0].lower() in HEADER:
        name, value = lines.pop(0).split()
        header[name.lower()] = float(value)
    try:
        shape = int(header["nrows"]), int(header["ncols"])
        cell = header["cellsize"]
    except KeyError as missing:
        raise mb.Damaged(f"The file doesn't say {missing}.") from None
    heights = np.loadtxt(io.StringIO(" ".join(lines)), dtype=np.float64).reshape(-1)
    if heights.size != shape[0] * shape[1] or min(shape) < 2 or cell <= 0:
        raise mb.Damaged(f"The file has {heights.size} heights, and not {shape[0]} rows of {shape[1]}.")
    missing = heights == header.get("nodata_value", -9999)
    if missing.all():
        raise mb.Damaged("The file has no heights.")
    heights[missing] = heights[~missing].min()
    return heights.reshape(shape)[::-1], cell


def solid(heights, cell):
    """Vertices and triangles of the terrain with walls and a floor."""
    rows, columns = heights.shape
    scale = WIDTH / (cell * (max(rows, columns) - 1))
    y, x = np.mgrid[0:rows, 0:columns] * cell * scale
    z = (heights - heights.min()) * scale + FLOOR
    top = np.stack([x, y, z], axis=2).reshape(-1, 3)
    bottom = top * (1, 1, 0)
    number = np.arange(rows * columns).reshape(rows, columns)
    a, b = number[:-1, :-1].ravel(), number[:-1, 1:].ravel()
    c, d = number[1:, 1:].ravel(), number[1:, :-1].ravel()
    surface = np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, d], 1)])
    # Once around, counterclockwise from above.
    rim = np.concatenate([number[0, :-1], number[:-1, -1], number[-1, :0:-1], number[:0:-1, 0]])
    after = np.roll(rim, -1)
    below = len(top)
    walls = np.concatenate([np.stack([rim, rim + below, after + below], 1),
                            np.stack([rim, after + below, after], 1)])
    return (np.concatenate([top, bottom]),
            np.concatenate([surface, surface[:, ::-1] + below, walls]))


@mb.importer(probe=probe)
def read(file, scene, job):
    heights, cell = read_grid(file)
    job.progress(0.5)
    step = (max(heights.shape) - 1) // LARGEST + 1
    if step > 1:
        job.warn(f"Only every {step}th height is used, as there are more than {LARGEST} in a row.")
        heights = heights[::step, ::step]
    scene.set_unit(1)
    scene.add_object().add_part(*solid(heights, cell * step))


@mb.exporter
def write(file, model, job):
    if file.extension != "off":
        raise mb.Unsupported("Height maps can only be read.")
    parts = model.parts
    file.write("OFF\n%d %d 0\n" % (sum(len(part.vertices) for part in parts),
                                   sum(len(part.triangles) for part in parts)))
    for part in parts:
        text = io.StringIO()
        np.savetxt(text, part.vertices, fmt="%.6g")
        file.write(text.getvalue())
    first = 0
    for number, part in enumerate(parts):
        text = io.StringIO()
        end = "" if part.color is None else " %d %d %d" % part.color[:3]
        np.savetxt(text, part.triangles + np.uint32(first), fmt="3 %d %d %d" + end)
        file.write(text.getvalue())
        first += len(part.vertices)
        job.progress((number + 1) / len(parts))
    if any(part.corner_colors is not None for part in parts):
        job.warn("OFF files have no colors for parts of a surface.")
