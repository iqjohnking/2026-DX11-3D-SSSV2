"""貼地流沙の板に使う、柔らかい砂塵の画像（RGBA PNG）を生成する。外部ライブラリは使わない。

使い方: python tools/generate_sand_drift_texture.py
出力: assets/texture/particle/sand_drift_band.png

RGB は白一色で、色は粒子の startColor／endColor で付ける。alpha は長手方向へ引き伸ばした雑音でできた
絹のような筋で、縁と両端は連続的に 0 へ消える（硬い縁や明暗の段は作らない）。
板の長手は画像の横（ground・velocity の板で速度方向へ伸びる向き）。
"""
import math
import os
import struct
import zlib

WIDTH = 256
HEIGHT = 64
SEED = 20261128

OUTPUT = os.path.join(os.path.dirname(__file__), "..", "assets", "texture", "particle", "sand_drift_band.png")


def hash01(ix, iz, seed):
    n = (ix * 374761393 + iz * 668265263 + seed * 982451653) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFFFF) / float(0xFFFFFF)


def smooth(t):
    return t * t * (3.0 - 2.0 * t)


def smoothstep(edge0, edge1, value):
    t = min(max((value - edge0) / (edge1 - edge0), 0.0), 1.0)
    return smooth(t)


def value_noise(x, z, seed):
    ix, iz = math.floor(x), math.floor(z)
    fx, fz = smooth(x - ix), smooth(z - iz)
    a = hash01(ix, iz, seed)
    b = hash01(ix + 1, iz, seed)
    c = hash01(ix, iz + 1, seed)
    d = hash01(ix + 1, iz + 1, seed)
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fz


def fbm(x, z, seed, octaves=4):
    total, amplitude, frequency, norm = 0.0, 1.0, 1.0, 0.0
    for octave in range(octaves):
        total += value_noise(x * frequency, z * frequency, seed + octave * 101) * amplitude
        norm += amplitude
        amplitude *= 0.5
        frequency *= 2.0
    return total / norm


def mask(u, v):
    """u は長手 0〜1、v は幅 0〜1。戻り値は 0〜1。"""
    x = u * 2.0 - 1.0
    y = v * 2.0 - 1.0
    # 全体の形：幅方向はガウス状、長手は前寄りが濃く後ろへ長く薄れる。両端と上下の縁は必ず 0。
    across = math.exp(-(y / 0.55) ** 2) * (1.0 - abs(y) ** 8)
    along = smoothstep(-1.0, -0.35, x) * (1.0 - smoothstep(0.55, 1.0, x)) * (0.75 + 0.25 * (x + 1.0) / 2.0)
    # 長手へ引き伸ばした雑音で、風に流れる筋を作る。幅方向の位置を少しうねらせて揃いすぎを避ける。
    bend = 0.08 * math.sin(u * 5.0 + 0.7)
    streaks = fbm(u * 2.5, (v + bend) * 14.0, SEED)
    # 大きな濃淡のむら。砂塵が塊で流れるように見せる。
    patches = fbm(u * 3.0 + 5.0, v * 2.0, SEED + 31, 3)
    density = smoothstep(0.32, 0.85, streaks) * (0.55 + 0.45 * smoothstep(0.3, 0.7, patches))
    return min(max(density * across * along, 0.0), 1.0)


def write_png_rgba(path, width, rows):
    raw = b"".join(b"\x00" + bytes(row) for row in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", width, len(rows), 8, 6, 0, 0, 0)
    with open(path, "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    values = [[mask((px + 0.5) / WIDTH, (py + 0.5) / HEIGHT) for px in range(WIDTH)] for py in range(HEIGHT)]
    peak = max(max(row) for row in values)
    # 一番濃い所を 1 にそろえ、濃さは粒子の色の alpha で調整する。
    rows = [[channel for value in row for channel in (255, 255, 255, int(round(value / peak * 255)))] for row in values]

    alphas = [row[i * 4 + 3] for row in rows for i in range(WIDTH)]
    border = [rows[0][i * 4 + 3] for i in range(WIDTH)] + [rows[-1][i * 4 + 3] for i in range(WIDTH)]
    border += [row[3] for row in rows] + [row[-1] for row in rows]
    # 板の四角が見えないよう縁は透明に近く、柔らかさのため中間の濃さが十分にあること。
    assert max(border) <= 2, "texture border must be transparent"
    midtones = sum(1 for alpha in alphas if 40 <= alpha <= 200) / len(alphas)
    assert midtones > 0.15, "too few soft midtones (%.2f)" % midtones

    os.makedirs(os.path.dirname(OUTPUT), exist_ok=True)
    write_png_rgba(OUTPUT, WIDTH, rows)
    print("wrote %s (%dx%d, midtones %.2f)" % (os.path.normpath(OUTPUT), WIDTH, HEIGHT, midtones))


if __name__ == "__main__":
    main()
