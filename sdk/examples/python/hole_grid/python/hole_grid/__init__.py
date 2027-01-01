"""An example of tools: drills a grid of holes, and paints what faces up."""

import mulciber as mb
import numpy as np


@mb.tool
def drill_grid(selection, settings, job):
    parts = [part for part in selection.parts if part.role == "solid"]
    if not parts:
        raise mb.PluginError("Nothing solid is selected.")
    for number, part in enumerate(parts):
        low, high = part.bounds
        places = grid(low, high, settings.width, settings.wall, settings.staggered)
        if len(places) > 2000:
            raise mb.PluginError(f"These would be {len(places)} holes. Make them larger.")
        if not len(places):
            job.warn(f"{part.name} is too small for a hole.")
            continue
        # Longer than the part, so that no thin skin stays at its ends.
        sides = 6 if settings.shape == "hexagon" else 48
        drill = mb.solid.cylinder(settings.width, high[2] - low[2] + 2, sides)
        part.replace(part.solid - [drill.moved(x, y, low[2] - 1) for x, y in places])
        job.progress((number + 1) / len(parts))


def grid(low, high, width, wall, staggered):
    """The middles of the holes. All holes and a wall around them fit into the bounds."""
    step = width + wall
    counts = np.floor((high[:2] - low[:2] - wall) / step + 1e-6).astype(int).clip(0)
    if counts.min() == 0:
        return []
    first = (low[:2] + high[:2]) / 2 - (counts - 1) * step / 2
    return [(first[0] + (column + row % 2 / 2 * staggered) * step, first[1] + row * step)
            for row in range(counts[1])
            for column in range(counts[0] - row % 2 * staggered)]


@mb.tool
def paint_top(selection, settings, job):
    if settings.filament is None:
        raise mb.PluginError("This needs a project with filaments.")
    for part in selection.parts:
        corners = part.vertices[part.triangles]
        normals = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
        lengths = np.linalg.norm(normals, axis=1)
        # The cosine of the angle between a triangle and the plate.
        is_top = normals[:, 2] > lengths * np.cos(np.radians(settings.angle))
        part.paint(np.where(is_top, settings.filament, 0))
