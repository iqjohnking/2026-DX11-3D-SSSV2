"""砂漠ステージの高度図（16-bit グレースケール PNG）を生成する。外部ライブラリは使わない。

使い方: python tools/generate_desert_heightmap.py
出力: assets/texture/terrain/desert_height_dune_layers.png

画素値 0〜65535 を高さ 0〜1 とし、実際の高さは desert.json の size.y を掛けた値になる。
WORLD_SIZE と MAX_HEIGHT は desert.json の size と合わせ、最大斜度の確認だけに使う。
"""
import math
import os
import struct
import zlib

RESOLUTION = 129          # 頂点数（128×128 マス）
WORLD_SIZE = 160.0        # desert.json の size.x / size.z
MAX_HEIGHT = 14.0         # desert.json の size.y
MAX_SLOPE_DEGREES = 35.0  # 移動は斜面を壁として扱わないため、急斜面を作らない
SEED = 20261126

OUTPUT = os.path.join(os.path.dirname(__file__), "..", "assets", "texture", "terrain", "desert_height_dune_layers.png")


def hash01(ix, iz, seed):
    n = (ix * 374761393 + iz * 668265263 + seed * 982451653) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFFFF) / float(0xFFFFFF)


def smooth(t):
    return t * t * (3.0 - 2.0 * t)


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


def smoothstep(edge0, edge1, value):
    t = min(max((value - edge0) / (edge1 - edge0), 0.0), 1.0)
    return smooth(t)


def height(u, v):
    """u, v は -1〜1。戻り値は 0〜1。"""
    # 風向きに沿った砂丘の稜線。ノイズで曲げ、場所ごとに高さを変える。
    wind = math.radians(25.0)
    along = u * math.cos(wind) + v * math.sin(wind)
    warp = fbm(u * 1.5 + 7.0, v * 1.5 - 3.0, SEED, 2) - 0.5
    ridge = 0.5 + 0.5 * math.sin(along * 9.0 + warp * 3.0)
    dunes = ridge ** 1.6 * (0.35 + 0.65 * fbm(u * 2.0, v * 2.0, SEED + 17, 2))
    swell = fbm(u * 0.8 - 11.0, v * 0.8 + 5.0, SEED + 41)
    # 前後の稜線をずらして、砂丘の重なりを作る。
    near_ridge = math.exp(-((v - (0.29 + 0.09 * math.sin(u * 2.7))) / 0.13) ** 2)
    far_ridge = math.exp(-((v - (0.68 - 0.05 * math.sin(u * 3.1 + 0.8))) / 0.16) ** 2)
    near_shape = 0.70 + 0.30 * math.cos(u * 3.2 - 0.6)
    far_shape = 0.82 + 0.18 * math.cos(u * 3.7 + 0.6)
    interior = dunes * 0.19 + swell * 0.10 + 0.24 * near_ridge * near_shape + 0.44 * far_ridge * far_shape

    # 中央は出現と戦闘のための平らな窪地。
    radius = math.hypot(u, v)
    interior *= smoothstep(0.12, 0.38, radius)

    # 外周は高い砂丘で囲み、地図の端を見せない。
    edge = max(abs(u), abs(v))
    # 正面は奥の稜線と外周の間に谷を残す。
    front = smoothstep(0.40, 0.85, v) * (1.0 - smoothstep(0.55, 0.95, abs(u)))
    rim_start = 0.60 + 0.12 * front
    rim_height = 0.55 + 0.20 * fbm(u * 1.5, v * 1.5, SEED + 59, 2) - 0.26 * front
    rim = smoothstep(rim_start, 1.0, edge) * rim_height
    return min(max(interior + rim, 0.0), 1.0)


def write_png16(path, width, rows):
    raw = b"".join(b"\x00" + struct.pack(">%dH" % width, *row) for row in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", width, len(rows), 16, 0, 0, 0, 0)
    with open(path, "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    n = RESOLUTION
    # 画像の上の行を +Z（奥）とする。StageGround の読み込みと同じ向き。
    grid = [[height(-1.0 + 2.0 * x / (n - 1), 1.0 - 2.0 * row / (n - 1)) for x in range(n)] for row in range(n)]

    cell = WORLD_SIZE / (n - 1)
    max_slope = 0.0
    # 描画と衝突で使う二つの三角形の斜度を測る。
    for row in range(n - 1):
        for x in range(n - 1):
            back_left = grid[row + 1][x]
            front_left = grid[row][x]
            front_right = grid[row][x + 1]
            back_right = grid[row + 1][x + 1]
            first_slope = math.hypot(front_right - front_left, front_left - back_left)
            second_slope = math.hypot(back_right - back_left, front_right - back_right)
            max_slope = max(max_slope, first_slope * MAX_HEIGHT / cell, second_slope * MAX_HEIGHT / cell)
    max_degrees = math.degrees(math.atan(max_slope))
    center = grid[n // 2][n // 2]
    assert max_degrees <= MAX_SLOPE_DEGREES, "slope %.1f deg exceeds %.1f" % (max_degrees, MAX_SLOPE_DEGREES)
    assert center < 0.01, "center must stay flat for spawning"

    os.makedirs(os.path.dirname(OUTPUT), exist_ok=True)
    write_png16(OUTPUT, n, [[int(round(value * 65535)) for value in row] for row in grid])
    print("wrote %s (%dx%d, max slope %.1f deg)" % (os.path.normpath(OUTPUT), n, n, max_degrees))


if __name__ == "__main__":
    main()
