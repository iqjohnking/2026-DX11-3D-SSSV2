"""Generate assets/icon/game.ico: three interlocked letters S on a dark rounded tile.

Where two letters cross, they alternate over and under so they read as linked. Run from the repository root:  python tools/generate_app_icon.py
"""
import numpy as np
from PIL import Image

SIZE = 1024
ICON_SIZES = [16, 24, 32, 48, 64, 128, 256]
BACKGROUND = (18, 22, 34)
COLORS = [(242, 178, 72), (250, 250, 250), (92, 184, 255)]
TILE_RADIUS = 0.2
# One S is two elliptical arcs joined by a straight spine. All lengths are in UV (x right, y down).
RADIUS_X, RADIUS_Y = 0.168, 0.14
CENTER_Y = 0.19  # from the tile center to each arc center
SPACING = 0.215
HALF_WIDTH = 0.039
GAP = 0.016  # dark rim that separates the upper letter from the lower one


def s_curve(center_x):
    # Leave each arc where the straight spine is tangent to both. A sloped spine keeps the letters apart in the middle.
    tangent = np.degrees(np.arccos(RADIUS_Y / CENTER_Y))
    upper = np.radians(np.linspace(25, 270 - tangent, 160))
    lower = np.radians(np.linspace(90 - tangent, -155, 160))
    x = np.concatenate([np.cos(upper), np.cos(lower)]) * RADIUS_X + center_x
    y = np.concatenate([-np.sin(upper) * RADIUS_Y - CENTER_Y, -np.sin(lower) * RADIUS_Y + CENTER_Y]) + 0.5
    return np.stack([x, y], axis=-1)


def distance_to_curve(points, curve):
    distance = np.full(points.shape[:-1], np.inf)
    for a, b in zip(curve[:-1], curve[1:]):
        edge, offset = b - a, points - a
        t = np.clip((offset @ edge) / max(edge @ edge, 1e-12), 0.0, 1.0)
        distance = np.minimum(distance, np.linalg.norm(offset - t[..., None] * edge, axis=-1))
    return distance


def main():
    coords = (np.arange(SIZE) + 0.5) / SIZE
    points = np.stack(np.meshgrid(coords, coords), axis=-1)
    coverage = lambda d: np.clip(0.5 - d * SIZE, 0.0, 1.0)[..., None]
    distances = [distance_to_curve(points, s_curve(0.5 + (i - 1) * SPACING)) for i in range(3)]

    def draw_stack(order):
        image = np.full((SIZE, SIZE, 3), BACKGROUND, dtype=float)
        for index in order:
            for half_width, color in ((HALF_WIDTH + GAP, BACKGROUND), (HALF_WIDTH, COLORS[index])):
                alpha = coverage(distances[index] - half_width)
                image = image * (1 - alpha) + np.array(color) * alpha
        return image

    # Neighbors cross once in each half. Reversing the stacking order between the halves links them.
    image = np.where(points[..., 1:] < 0.5, draw_stack([2, 1, 0]), draw_stack([0, 1, 2]))

    corner = np.maximum(np.abs(points - 0.5) - (0.5 - TILE_RADIUS), 0.0)
    alpha = coverage(np.linalg.norm(corner, axis=-1) - TILE_RADIUS)
    rgba = np.round(np.concatenate([image, alpha * 255], axis=-1)).astype(np.uint8)
    icon = Image.fromarray(rgba, "RGBA")
    icon.save("assets/icon/game.ico", sizes=[(size, size) for size in ICON_SIZES])
    return icon


if __name__ == "__main__":
    main()
