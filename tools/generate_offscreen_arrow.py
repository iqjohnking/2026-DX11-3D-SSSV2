"""Generate assets/texture/offscreen_enemy_arrow.png: an opaque white dart-shaped arrow with a black outline.

The tip points to the top of the image (v = 0). The sprite tint multiplies these colors, so a white tint keeps them. Run from the repository root:  python tools/generate_offscreen_arrow.py
"""
import numpy as np
from PIL import Image

SIZE = 128
# Dart outline in UV (x right, y down): tip, right wing, notch, left wing.
POLYGON = np.array([[0.5, 0.08], [0.9, 0.82], [0.5, 0.62], [0.1, 0.82]])
EDGE = 1.5 / SIZE  # anti-aliasing width in UV
OUTLINE = 0.05  # black outline width in UV


def signed_distance(points, polygon):
    """Negative inside the polygon, positive outside."""
    distance = np.full(points.shape[:-1], np.inf)
    inside = np.zeros(points.shape[:-1], dtype=bool)
    for i in range(len(polygon)):
        a, b = polygon[i], polygon[i - 1]
        edge, offset = b - a, points - a
        t = np.clip((offset @ edge) / (edge @ edge), 0.0, 1.0)
        distance = np.minimum(distance, np.linalg.norm(offset - t[..., None] * edge, axis=-1))
        crosses = (a[1] > points[..., 1]) != (b[1] > points[..., 1])
        x = a[0] + (points[..., 1] - a[1]) * (b[0] - a[0]) / (b[1] - a[1] + 1e-12)
        inside ^= crosses & (points[..., 0] < x)
    return np.where(inside, -distance, distance)


def main():
    coords = (np.arange(SIZE) + 0.5) / SIZE
    points = np.stack(np.meshgrid(coords, coords), axis=-1)
    d = signed_distance(points, POLYGON)
    # Opaque everywhere inside; only the outermost pixels are blended to avoid jagged edges.
    alpha = np.clip(0.5 - d / EDGE, 0.0, 1.0)
    # White fill inside a black outline, with the same narrow blend between them.
    white = np.clip(0.5 - (d + OUTLINE) / EDGE, 0.0, 1.0)
    rgba = np.zeros((SIZE, SIZE, 4), dtype=np.uint8)
    rgba[..., :3] = np.round(white * 255).astype(np.uint8)[..., None]
    rgba[..., 3] = np.round(alpha * 255).astype(np.uint8)
    Image.fromarray(rgba, "RGBA").save("assets/texture/offscreen_enemy_arrow.png")


if __name__ == "__main__":
    main()
