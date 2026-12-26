#!/usr/bin/env python3
"""Draws the app's icon, a cube with a round hole, in every format that the systems need.

Needs Pillow. Run it only after changing the drawing: the results are in the repository.
"""

import math
import pathlib

from PIL import Image, ImageDraw

SIZE = 1024
SMOOTHING = 4  # Drawn this much larger, and then made smaller.
TOP, LEFT, RIGHT = (246, 178, 107), (224, 138, 60), (168, 92, 32)
HOLE, HOLE_WALL = (74, 38, 14), (124, 66, 22)


def draw() -> Image.Image:
    size = SIZE * SMOOTHING
    image = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    canvas = ImageDraw.Draw(image)
    edge = size * 0.47

    def place(x: float, y: float, z: float) -> tuple[float, float]:
        """Where a point of a cube from -1 to 1 is in the picture, seen from a corner."""
        across = (x - y) * math.cos(math.radians(30))
        up = z - (x + y) * math.sin(math.radians(30))
        return size / 2 + across * edge / 2, size / 2 - up * edge / 2

    def face(points: list[tuple[float, float, float]], color: tuple[int, int, int]) -> None:
        canvas.polygon([place(*point) for point in points], fill=color)

    def circle(z: float, radius: float) -> list[tuple[float, float]]:
        steps = 360
        return [
            place(radius * math.cos(i * math.tau / steps), radius * math.sin(i * math.tau / steps), z)
            for i in range(steps)
        ]

    face([(-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)], TOP)
    face([(-1, 1, 1), (1, 1, 1), (1, 1, -1), (-1, 1, -1)], LEFT)
    face([(1, -1, 1), (1, 1, 1), (1, 1, -1), (1, -1, -1)], RIGHT)

    # Of the hole, the wall is seen, and the dark inside through the same opening.
    opening = Image.new("L", image.size, 0)
    ImageDraw.Draw(opening).polygon(circle(1, 0.62), fill=255)
    inside = Image.new("RGBA", image.size, HOLE_WALL)
    ImageDraw.Draw(inside).polygon(circle(0.35, 0.62), fill=HOLE)
    image.paste(inside, (0, 0), opening)
    return image.resize((SIZE, SIZE), Image.Resampling.LANCZOS)


def main() -> None:
    folder = pathlib.Path(__file__).resolve().parent
    image = draw()
    image.resize((256, 256), Image.Resampling.LANCZOS).save(folder / "mulciber.png", optimize=True)
    image.save(folder / "mulciber.ico", sizes=[(n, n) for n in (16, 20, 24, 32, 40, 48, 64, 128, 256)])
    image.save(folder / "mulciber.icns")


if __name__ == "__main__":
    main()
