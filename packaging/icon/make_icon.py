#!/usr/bin/env python3
"""Draws the app's icon, an anvil with a glowing top, in every format that the systems need.

Needs Pillow and NumPy. Run it only after changing the drawing: the results are in the repository.
samples/make_anvil.py makes a model for printing from the same shapes, so run that too.
"""

import math
import pathlib

import numpy as np
from PIL import Image, ImageDraw

SIZE = 1024
SMOOTHING = 2  # Drawn this much larger, and then made smaller.
MARGIN = 0.03  # Of the size, on each side.
SHADOW, STEEL, SHINE = (26, 32, 42), (112, 130, 152), (206, 218, 230)
HOLE, FOOT = (24, 29, 38), (142, 158, 178)
EMBER, GLOW, HOT = (226, 74, 18), (255, 128, 28), (255, 206, 96)
LIGHT = np.array([0.2, 0.52, 0.83])

Point = tuple[float, float, float]
Face = tuple[list[Point], tuple[int, int, int] | None]  # Without a color, it is shaded.


def section(z: float, left: float, right: float, half_width: float) -> list[Point]:
    """A level rectangle: one step of the body, from below to above."""
    y = half_width
    return [(left, -y, z), (right, -y, z), (right, y, z), (left, y, z)]


def between(first: list[Point], second: list[Point]) -> list[Face]:
    """The sides that connect two outlines with equally many points."""
    count = len(first)
    return [([first[i], first[(i + 1) % count], second[(i + 1) % count], second[i]], None)
            for i in range(count)]


def foot() -> list[list[Point]]:
    return [section(0, -0.62, 0.62, 0.42), section(0.17, -0.62, 0.62, 0.42)]


def waist() -> list[list[Point]]:
    """Narrowest in the middle, on a smooth curve."""
    steps = []
    for i in range(33):
        t = i / 32
        narrow = math.sin(math.pi * t)
        steps.append(section(0.17 + 0.43 * t, -0.45 + 0.13 * narrow - 0.12 * t,
                             0.45 - 0.13 * narrow, 0.27 - 0.08 * narrow + 0.02 * t))
    return steps


def body() -> list[list[Point]]:
    """With the heel, as its outline from the side. In one piece, so that no seams show."""
    side = [(-1.0, 1.0), (-1.0, 0.76), (-0.62, 0.76), (-0.62, 0.6), (0.5, 0.6), (0.5, 1.0)]
    return [[(x, y, z) for x, z in side] for y in (-0.3, 0.3)]


def horn() -> list[list[Point]]:
    """A half cone with a flat top, whose lower side curves up to the point."""
    rings = []
    for i in range(41):
        t = i / 40
        radius = 0.27 * max(0.0, 1 - t ** 1.5) ** 0.72
        rings.append([(0.5 + 0.85 * t, radius * math.cos(a), 0.95 - 1.12 * radius * math.sin(a))
                      for a in (math.pi * k / 40 for k in range(41))])
    return rings


def hole(z: float) -> list[Point]:
    """The square hole for tools, at a height."""
    return [(x, y, z) for x, y in ((-0.86, -0.09), (-0.68, -0.09), (-0.68, 0.09), (-0.86, 0.09))]


def anvil() -> list[Face]:
    """The horn points along x, and the top is at z = 1."""
    faces: list[Face] = []
    for steps, top in ((foot(), FOOT), (waist(), None), (body(), None)):
        for lower, upper in zip(steps, steps[1:]):
            faces += between(lower, upper)
        faces.append((steps[-1], top))
    rings = horn()
    for first, second in zip(rings, rings[1:]):
        faces += between(first, second)[:-1]
    faces.append(([ring[0] for ring in rings] + [ring[-1] for ring in reversed(rings)], None))

    faces.append((hole(1.001), HOLE))
    return faces


def place(point: Point) -> tuple[float, float, float]:
    """Where a point is in the picture, seen from a corner, and how near it is."""
    x, y, z = point
    turn = math.radians(30)
    return (x - y) * math.cos(turn), (x + y) * math.sin(turn) - z, x + y + z


def shade(points: list[Point]) -> tuple[int, int, int]:
    corners = np.array(points)
    # Newell's method, which also works if two corners are the same.
    normal = sum(np.cross(a, b) for a, b in zip(corners, np.roll(corners, -1, axis=0)))
    length = np.linalg.norm(normal)
    if length == 0:
        return STEEL
    normal = normal / length
    if normal.sum() < 0:  # Of the two sides, the one that is seen.
        normal = -normal
    light = max(0.0, float(normal @ LIGHT))
    low, high, t = SHADOW, STEEL, light / 0.6
    if light > 0.6:
        low, high, t = STEEL, SHINE, min(1.0, (light - 0.6) / 0.18)
    return tuple(round(a + (b - a) * t) for a, b in zip(low, high))


def heated(color: np.ndarray, x: np.ndarray, z: np.ndarray, is_top: bool) -> np.ndarray:
    """The color of steel that glows at the top, most in the middle, and less down the sides."""
    if is_top:
        heat = np.exp(-(((x - 0.1) / 0.55) ** 2))[:, None]
        return np.array(GLOW) * (1 - heat) + np.array(HOT) * heat
    heat = 0.85 * ((z - 0.66) / 0.34).clip(0, 1)[:, None] ** 1.6
    return color * (1 - heat) + np.array(EMBER) * heat


def draw() -> Image.Image:
    size = SIZE * SMOOTHING
    faces = anvil()
    places = np.array([place(p) for points, _ in faces for p in points])
    low, high = places.min(axis=0), places.max(axis=0)
    scale = size * (1 - 2 * MARGIN) / max(high[:2] - low[:2])
    middle = (low[:2] + high[:2]) / 2

    colors = np.zeros((size, size, 4), np.uint8)
    nearest = np.full((size, size), -np.inf)
    for points, color in faces:
        corners = np.array([place(p) for p in points])
        corners[:, :2] = (corners[:, :2] - middle) * scale + size / 2
        # How near each place of a flat face is changes evenly over the picture.
        across = np.c_[corners[:, :2], np.ones(len(corners))]
        plane, _, rank, _ = np.linalg.lstsq(across, corners[:, 2], rcond=None)
        if rank < 3:
            continue  # Seen from its edge.
        x0, y0 = np.floor(corners[:, :2].min(axis=0)).astype(int).clip(0, size - 1)
        x1, y1 = np.ceil(corners[:, :2].max(axis=0)).astype(int).clip(0, size - 1) + 1
        mask = Image.new("1", (int(x1 - x0), int(y1 - y0)))
        ImageDraw.Draw(mask).polygon([(x - x0, y - y0) for x, y, _ in corners], fill=1, outline=1)
        rows, columns = np.mgrid[y0:y1, x0:x1]
        near = plane[0] * columns + plane[1] * rows + plane[2]
        seen = np.array(mask) & (near > nearest[y0:y1, x0:x1])
        nearest[y0:y1, x0:x1][seen] = near[seen]
        # Back from the picture to the place on the anvil.
        right = (columns[seen] - size / 2) / scale + middle[0]
        down = (rows[seen] - size / 2) / scale + middle[1]
        z = (near[seen] - 2 * down) / 3
        x = (near[seen] - z + right / math.cos(math.radians(30))) / 2
        heights = [point[2] for point in points]
        is_top = color is None and min(heights) > 0.9 and max(heights) - min(heights) < 1e-6
        pixels = np.tile(np.array(color or shade(points), float), (len(z), 1))
        if color is None:
            pixels = heated(pixels, x, z, is_top)
        colors[y0:y1, x0:x1][seen] = np.c_[pixels.round(), np.full(len(z), 255)]
    return Image.fromarray(colors).resize((SIZE, SIZE), Image.Resampling.LANCZOS)


def main() -> None:
    folder = pathlib.Path(__file__).resolve().parent
    image = draw()
    image.resize((256, 256), Image.Resampling.LANCZOS).save(folder / "mulciber.png", optimize=True)
    sizes = [(n, n) for n in (16, 20, 24, 32, 40, 48, 64, 128, 256)]
    image.save(folder / "mulciber.ico", sizes=sizes)
    image.save(folder / "mulciber.icns")


if __name__ == "__main__":
    main()
