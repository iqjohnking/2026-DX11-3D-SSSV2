"""貼地流沙の板に使う、柔らかい砂塵のアニメーションアトラス（RGBA PNG）を生成する。外部ライブラリは使わない。

使い方: python tools/generate_sand_drift_texture.py
出力: assets/texture/particle/sand_drift_atlas.png

行＝見た目の種類（VARIANTS 行）、列＝時間（FRAMES 列）。particles.json の層は randomAtlasRow で粒子ごとに行を選び、
textureSequence で寿命に合わせて列を進める。同じ形の線が並ばず、各線は流れながら形を変える。
RGB は白一色で、色は粒子の startColor／endColor で付ける。alpha は長手方向へ伸ばした三次元の雑音でできた
絹のような筋で、時間とともに前（右）へ流れて形を変える。縁と両端は連続的に 0 へ消える（硬い縁は作らない）。
板の長手は画像の横（ground・velocity の板で速度方向へ伸びる向き）。筋は長手と平行。
"""
import math
import os
import struct
import zlib

FRAME_WIDTH = 256
FRAME_HEIGHT = 64
VARIANTS = 4
FRAMES = 8
SEED = 20261128

OUTPUT = os.path.join(os.path.dirname(__file__), "..", "assets", "texture", "particle", "sand_drift_atlas.png")


def hash01(ix, iy, iz, seed):
    n = (ix * 374761393 + iy * 668265263 + iz * 2147483647 + seed * 982451653) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFFFF) / float(0xFFFFFF)


def smooth(t):
    return t * t * (3.0 - 2.0 * t)


def smoothstep(edge0, edge1, value):
    t = min(max((value - edge0) / (edge1 - edge0), 0.0), 1.0)
    return smooth(t)


def value_noise3(x, y, z, seed):
    ix, iy, iz = math.floor(x), math.floor(y), math.floor(z)
    fx, fy, fz = smooth(x - ix), smooth(y - iy), smooth(z - iz)

    def plane(k):
        a = hash01(ix, iy, k, seed)
        b = hash01(ix + 1, iy, k, seed)
        c = hash01(ix, iy + 1, k, seed)
        d = hash01(ix + 1, iy + 1, k, seed)
        top = a + (b - a) * fx
        return top + ((c + (d - c) * fx) - top) * fy

    near = plane(iz)
    return near + (plane(iz + 1) - near) * fz


def fbm3(x, y, z, seed, octaves=3):
    total, amplitude, frequency, norm = 0.0, 1.0, 1.0, 0.0
    for octave in range(octaves):
        total += value_noise3(x * frequency, y * frequency, z * frequency, seed + octave * 101) * amplitude
        norm += amplitude
        amplitude *= 0.5
        frequency *= 2.0
    return total / norm


def mask(u, v, variant, time):
    """u は長手 0〜1、v は幅 0〜1、time は寿命の進み 0〜1。戻り値は 0〜1（正規化前）。"""
    x = u * 2.0 - 1.0
    y = v * 2.0 - 1.0
    # 種類ごとに帯の中心と太さを少し変える。上下の縁と両端は必ず 0。
    center = (hash01(variant, 0, 0, SEED) - 0.5) * 0.2
    width = 0.45 + 0.15 * hash01(variant, 1, 0, SEED)
    across = math.exp(-((y - center) / width) ** 2) * (1.0 - abs(y) ** 8)
    along = smoothstep(-1.0, -0.35, x) * (1.0 - smoothstep(0.55, 1.0, x)) * (0.75 + 0.25 * (x + 1.0) / 2.0)
    # 長手へ伸ばした筋。時間で前へ流し、三次元目で形を少しずつ変える。
    streaks = fbm3(u * 2.5 - time * 0.9, v * 14.0 + variant * 7.3, time * 1.2 + variant * 3.1, SEED)
    patches = fbm3(u * 3.0 + 5.0 + variant * 11.0 - time * 0.6, v * 2.0, time * 0.8, SEED + 31, 2)
    density = smoothstep(0.32, 0.85, streaks) * (0.55 + 0.45 * smoothstep(0.3, 0.7, patches))
    return density * across * along


def write_png_rgba(path, width, rows):
    raw = b"".join(b"\x00" + bytes(row) for row in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", width, len(rows), 8, 6, 0, 0, 0)
    with open(path, "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    # frames[variant][frame] = FRAME_HEIGHT 行 × FRAME_WIDTH 列の濃さ。
    frames = [[[[mask((px + 0.5) / FRAME_WIDTH, (py + 0.5) / FRAME_HEIGHT, variant, frame / FRAMES)
                 for px in range(FRAME_WIDTH)] for py in range(FRAME_HEIGHT)]
               for frame in range(FRAMES)] for variant in range(VARIANTS)]
    peak = max(value for variant in frames for frame in variant for row in frame for value in row)
    alpha = [[[[int(round(value / peak * 255)) for value in row] for row in frame] for frame in variant] for variant in frames]

    for variant in alpha:
        for frame in variant:
            # 隣のコマへにじまないよう、各コマの縁は透明に近いこと。
            border = frame[0] + frame[-1] + [row[0] for row in frame] + [row[-1] for row in frame]
            assert max(border) <= 2, "frame border must be transparent"

    def difference(a, b):
        return sum(abs(p - q) for row_a, row_b in zip(a, b) for p, q in zip(row_a, row_b)) / (FRAME_WIDTH * FRAME_HEIGHT)

    # 動きがなめらかであること（隣のコマは、離れたコマより似ている）。
    near = sum(difference(variant[f], variant[f + 1]) for variant in alpha for f in range(FRAMES - 1)) / (VARIANTS * (FRAMES - 1))
    far = sum(difference(variant[f], variant[f + 4]) for variant in alpha for f in range(FRAMES - 4)) / (VARIANTS * (FRAMES - 4))
    assert 0.0 < near < far, "animation must change gradually (near %.2f, far %.2f)" % (near, far)
    # 種類どうしは見た目が違うこと。
    between = sum(difference(alpha[a][0], alpha[a + 1][0]) for a in range(VARIANTS - 1)) / (VARIANTS - 1)
    assert between > near, "variants must differ more than neighbouring frames (%.2f vs %.2f)" % (between, near)

    rows = []
    for variant in alpha:
        for py in range(FRAME_HEIGHT):
            row = []
            for frame in variant:
                for value in frame[py]:
                    row += [255, 255, 255, value]
            rows.append(row)
    os.makedirs(os.path.dirname(OUTPUT), exist_ok=True)
    write_png_rgba(OUTPUT, FRAME_WIDTH * FRAMES, rows)
    print("wrote %s (%dx%d, %d variants x %d frames, frame change %.2f / %.2f, variants %.2f)" % (
        os.path.normpath(OUTPUT), FRAME_WIDTH * FRAMES, FRAME_HEIGHT * VARIANTS, VARIANTS, FRAMES, near, far, between))


if __name__ == "__main__":
    main()
