"""建物と足場の面全体に重ねる砂ぼこりの画像を作る。

dust_side.png は壁用（下端が根元の積もった砂。上半分は高い壁で折り返して使う）、dust_top.png は上面用。
アルファが砂の濃さ。どちらも縦横につながるので、建物のワールド投影で繰り返しても切れない。

実行: python tools/generate_dust_overlay.py
"""

import math
import os

from generate_sand_drift_texture import hash01, smooth, smoothstep, write_png_rgba

SIZE = 512
SEED = 20261210
OUTPUT = os.path.join(os.path.dirname(__file__), "..", "assets", "texture", "terrain")


def noise(u, v, cells_u, cells_v, seed):
    x, y = u * cells_u, v * cells_v
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = smooth(x - ix), smooth(y - iy)

    def corner(dx, dy):
        return hash01((ix + dx) % cells_u, (iy + dy) % cells_v, 0, seed)

    top = corner(0, 0) + (corner(1, 0) - corner(0, 0)) * fx
    bottom = corner(0, 1) + (corner(1, 1) - corner(0, 1)) * fx
    return top + (bottom - top) * fy


def fbm(u, v, cells_u, cells_v, seed):
    return sum(noise(u, v, cells_u << i, cells_v << i, seed + i * 101) * w for i, w in enumerate((4, 2, 1))) / 7


def side(u, v):
    # 輪郭を大きなノイズでゆがめ、筆でぼかしたような形にする。
    warp = fbm(u, v, 6, 6, SEED) - 0.5
    height = 1.0 - v + warp * 0.3
    base = (1.0 - smoothstep(0.0, 0.3 + 0.4 * fbm(u, v, 4, 2, SEED + 1), height)) * 0.95
    streak = (smoothstep(0.5, 0.75, fbm(u + warp * 0.03, v, 20, 2, SEED + 2))
              * smoothstep(0.35, 0.7, fbm(u, v, 5, 3, SEED + 3)) * 0.6)
    film = 0.08 + 0.3 * smoothstep(0.45, 0.75, fbm(u + warp * 0.2, v + warp * 0.2, 4, 4, SEED + 4))
    return 1.0 - (1.0 - base) * (1.0 - streak) * (1.0 - film)


def top(u, v):
    warp = fbm(u, v, 5, 5, SEED + 5) - 0.5
    drift = smoothstep(0.4, 0.7, fbm(u + warp * 0.25, v + warp * 0.25, 3, 3, SEED + 6))
    return 0.25 + 0.6 * drift


def pixel(u, v, alpha):
    tone = smoothstep(0.3, 0.7, fbm(u, v, 12, 12, SEED + 7))
    dark, light = (184, 156, 124), (206, 180, 144)
    return [int(round(d + (l - d) * tone)) for d, l in zip(dark, light)] + [int(round(alpha * 255))]


def main():
    for name, function in (("dust_side", side), ("dust_top", top)):
        rows = []
        for py in range(SIZE):
            v = (py + 0.5) / SIZE
            rows.append([c for px in range(SIZE) for c in pixel((px + 0.5) / SIZE, v, function((px + 0.5) / SIZE, v))])
        if function is side:
            alpha = [sum(row[3::4]) / SIZE for row in rows]
            assert alpha[-1] > alpha[SIZE // 2] + 80, "sand must gather at the bottom of walls"
        write_png_rgba(os.path.join(OUTPUT, name + ".png"), SIZE, rows)


if __name__ == "__main__":
    main()
