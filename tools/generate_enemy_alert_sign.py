"""Generate assets/texture/enemy_alert_sign.png: a flat low-poly exclamation mark in the robot's armor colors.

The mark touches the bottom of the image, because the game squashes and stretches it from its bottom edge. The sprite tint multiplies these colors, so a white tint keeps them. Run from the repository root:  python tools/generate_enemy_alert_sign.py
"""
import numpy as np
from PIL import Image, ImageDraw

WIDTH, HEIGHT = 128, 256
SAMPLES = 8  # anti-aliasing samples per pixel side
FRAME = 4.0  # dark frame width in pixels, outside the shapes below
TRIM = 9.0  # orange trim width in pixels, inside the shapes below
# Cream armor, orange stripes and dark joints of the robot, brightened to stay readable at a distance.
CREAM, ORANGE, DARK = (222, 214, 186), (214, 106, 32), (18, 26, 26)
CENTER = WIDTH / 2
# Clockwise. A bar with cut upper corners that narrows downward, like the robot's torso, and a hexagonal dot, like its joints.
BAR = [(CENTER - 28, 8), (CENTER + 28, 8), (CENTER + 41, 23), (CENTER + 15, 172), (CENTER - 15, 172), (CENTER - 41, 23)]
DOT = [(CENTER - 14, 198), (CENTER + 14, 198), (CENTER + 28, 223), (CENTER + 14, 248), (CENTER - 14, 248), (CENTER - 28, 223)]


def expand(polygon, distance):
    """Move every edge outward (inward if negative) and keep the corners sharp."""
    points = np.array(polygon, dtype=float)
    lines = []
    for i in range(len(points)):
        edge = points[(i + 1) % len(points)] - points[i]
        edge /= np.linalg.norm(edge)
        lines.append((points[i] + np.array([edge[1], -edge[0]]) * distance, edge))
    corners = []
    for i in range(len(lines)):
        (a, u), (b, v) = lines[i - 1], lines[i]
        t = np.linalg.solve(np.stack([u, -v], axis=1), b - a)[0]
        corners.append(tuple(a + u * t))
    return corners


def coverage(polygons):
    mask = Image.new("L", (WIDTH * SAMPLES, HEIGHT * SAMPLES))
    draw = ImageDraw.Draw(mask)
    for polygon in polygons:
        draw.polygon([(x * SAMPLES, y * SAMPLES) for x, y in polygon], fill=255)
    return np.asarray(mask, dtype=float).reshape(HEIGHT, SAMPLES, WIDTH, SAMPLES).mean(axis=(1, 3)) / 255


def main():
    frame = coverage([expand(BAR, FRAME), expand(DOT, FRAME)])
    trim = coverage([BAR, DOT])[..., None]
    body = coverage([expand(BAR, -TRIM), expand(DOT, -TRIM)])[..., None]
    rgba = np.zeros((HEIGHT, WIDTH, 4))
    # Transparent pixels keep the frame color, so filtering does not tint the edge.
    rgba[..., :3] = np.array(DARK) * (1.0 - trim) + np.array(ORANGE) * trim
    rgba[..., :3] = rgba[..., :3] * (1.0 - body) + np.array(CREAM) * body
    rgba[..., 3] = frame * 255
    Image.fromarray(np.round(rgba).astype(np.uint8), "RGBA").save("assets/texture/enemy_alert_sign.png")


if __name__ == "__main__":
    main()
