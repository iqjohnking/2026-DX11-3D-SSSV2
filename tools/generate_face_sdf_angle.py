"""Lucian の顔 SDF（FaceSDF_UV.png）を、画素ごとの「顔のどの向きか」を持つ角度テクスチャへ変換する。

使い方（Blender で実行する。FBX から顔の輪郭を読むため）:
    "C:\\Program Files\\Blender Foundation\\Blender 5.2\\blender.exe" -b --factory-startup --python tools/generate_face_sdf_angle.py
入力: assets/model/DrHeart_Lucian_SF/DX11_Lucian_SF_1011.fbx（読むだけ。書き出さない）
      assets/model/DrHeart_Lucian_SF/FaceSDF_UV.png（元の美術素材。変更しない）
出力: assets/model/DrHeart_Lucian_SF/FaceSDF_Angle.png

出力の値 v（0〜1）は顔の水平方向の向き。0.5 が正面、0.25 が左の真横、0.75 が FaceSDFRight 側の真横、0 と 1 が真後ろ（角度 = (v - 0.5) * 360°）。
R は右からの光、G は左からの光で使う。shader は光の回り込む角度と比べ、身体と同じ角度で暗くなるようにする。

角度 = 頭の形から決まる向き + 元画像から取った陰影の形。
1. 頭の形: MAT_FaceSDF の三角形を UV1（FaceSDF）の上で調べ、行ごとに顔の左右の端を求める。各行で
   端を真横（±90°）とする楕円の頭とみなし、角度 = asin((u - 行の中心) / 行の半幅)。中央は縦にまっすぐ、両脇は輪郭に沿う。
   輪郭の外は描かれないが、真横の値に張り付くと境目が雑点になるため、真横から先も同じ側へ角度を延ばす。
2. 陰影の形: 元の R／G は左右の大まかな勾配に鼻影・口・頬の形が重なったもの。勾配は片側だけ斜めに描かれていて
   頭の形と合わないため使わない。元画像を角度へ広げ（各列の中央値から「値 → 位置」の対応を作る）、
   その形を含まないなだらかな図との差を形とする。差の大きい鼻影（130°〜180°）だけを残し、40° 未満の差
   （8 bit の量化の縞、口・頬のわずかな形）は捨てて境目を滑らかにする。輪郭の外の差も捨てる。
   光と反対側へずれた分（陰影）だけを残し、光の側へずれた分
   （もう一方の通道の陰影を反相したような光点）は捨てる。変換前に抖動のような 1 段の揺れをならす。B は使わないので 0。
"""
import bisect
import math
import os
import struct
import zlib

try:
    import bpy
except ImportError:
    raise SystemExit("Run this script with Blender: blender -b --factory-startup --python tools/generate_face_sdf_angle.py")

DIRECTORY = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "model", "DrHeart_Lucian_SF")
MODEL = os.path.join(DIRECTORY, "DX11_Lucian_SF_1011.fbx")
INPUT = os.path.join(DIRECTORY, "FaceSDF_UV.png")
OUTPUT = os.path.join(DIRECTORY, "FaceSDF_Angle.png")
# 顔の上下の端（髪の生え際・顎）を外し、勾配が素直な範囲だけで対応を作る。
ROW_FIRST = 150
ROW_LAST = 849
# 列の中央値をならす幅（画素）。鼻・口の局所的な形を対応に混ぜない。
SMOOTH_WIDTH = 33
# 自己確認に使う鼻の両脇の菱形の中心（画素）。
NOSE_ROW = 790
NOSE_LEFT_COLUMN = 467
NOSE_RIGHT_COLUMN = 553
# 元画像の抖動のような 1 段の揺れが、角度にすると数度の跳びになって陰影の縁を荒らすため、変換前にならす半径（画素）。
# 鼻の菱形（約 40 画素）は残る大きさ。
PRESMOOTH_RADIUS = 2
# なだらかな向きの図を作る区画の大きさ（画素）と、区画の中央値をならす窓（区画数）。鼻・口・頬の形より大きくする。
BASE_CELL = 16
BASE_WINDOW = 7
FACE_MATERIAL = "MAT_FaceSDF"
FACE_UV_LAYER = "FaceSDF"
# 低い多角形の輪郭の折れを、行の方向にならす幅（行）。
OUTLINE_SMOOTH_ROWS = 33
# これより小さい陰影の形（度）は捨て、超えた分だけを残す。鼻影は 130° 以上、ほかは 35° 以下。
SHAPE_FLOOR_DEGREES = 40.0


def read_png_rgb8(path):
    """8-bit RGB、インターレースなしの PNG だけを読む。行ごとの [(r, g, b), ...] を返す。"""
    with open(path, "rb") as file:
        data = file.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(path + " is not a PNG file.")
    position = 8
    width = height = 0
    compressed = bytearray()
    while position < len(data):
        length, kind = struct.unpack(">I4s", data[position:position + 8])
        body = data[position + 8:position + 8 + length]
        position += 12 + length
        if kind == b"IHDR":
            width, height, depth, color, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if depth != 8 or color != 2 or interlace != 0:
                raise ValueError(path + " must be 8-bit RGB without interlace.")
        elif kind == b"IDAT":
            compressed += body
        elif kind == b"IEND":
            break
    raw = zlib.decompress(bytes(compressed))
    stride = width * 3
    rows = []
    previous = bytearray(stride)
    offset = 0
    for _ in range(height):
        kind = raw[offset]
        line = bytearray(raw[offset + 1:offset + 1 + stride])
        offset += 1 + stride
        for i in range(stride):
            left = line[i - 3] if i >= 3 else 0
            up = previous[i]
            upper_left = previous[i - 3] if i >= 3 else 0
            if kind == 1:
                line[i] = (line[i] + left) & 0xFF
            elif kind == 2:
                line[i] = (line[i] + up) & 0xFF
            elif kind == 3:
                line[i] = (line[i] + (left + up) // 2) & 0xFF
            elif kind == 4:
                estimate = left + up - upper_left
                pa, pb, pc = abs(estimate - left), abs(estimate - up), abs(estimate - upper_left)
                predictor = left if pa <= pb and pa <= pc else (up if pb <= pc else upper_left)
                line[i] = (line[i] + predictor) & 0xFF
            elif kind != 0:
                raise ValueError(path + " uses an unknown PNG filter.")
        rows.append([(line[i], line[i + 1], line[i + 2]) for i in range(0, stride, 3)])
        previous = line
    return rows


def write_png_rgb8(path, rows):
    width, height = len(rows[0]), len(rows)
    raw = bytearray()
    for row in rows:
        raw.append(0)
        for pixel in row:
            raw.extend(pixel)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n")
        file.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)))
        file.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
        file.write(chunk(b"IEND", b""))


def box_blur(grid, radius):
    """端の値を延ばした、縦横に分けた平均。"""
    height, width = len(grid), len(grid[0])
    size = radius * 2 + 1
    horizontal = []
    for row in grid:
        padded = [row[0]] * radius + row + [row[-1]] * radius
        total = sum(padded[:size])
        line = [total / size]
        for x in range(1, width):
            total += padded[x + size - 1] - padded[x - 1]
            line.append(total / size)
        horizontal.append(line)
    result = [[0.0] * width for _ in range(height)]
    for x in range(width):
        column = [horizontal[y][x] for y in range(height)]
        padded = [column[0]] * radius + column + [column[-1]] * radius
        total = sum(padded[:size])
        result[0][x] = total / size
        for y in range(1, height):
            total += padded[y + size - 1] - padded[y - 1]
            result[y][x] = total / size
    return result


def build_curve(rows, channel, sign):
    """列ごとの中央値から、左端から右端へ単調に増える「符号付きの値」の曲線を作る。"""
    width = len(rows[0])
    curve = []
    for column in range(width):
        values = sorted(rows[row][column][channel] for row in range(ROW_FIRST, ROW_LAST + 1))
        curve.append(sign * values[len(values) // 2])
    # 単調にし、端を伸ばしてならし、もう一度単調にする。
    for column in range(1, width):
        curve[column] = max(curve[column], curve[column - 1])
    half = SMOOTH_WIDTH // 2
    padded = [curve[0]] * half + curve + [curve[-1]] * half
    curve = [sum(padded[column:column + SMOOTH_WIDTH]) / SMOOTH_WIDTH for column in range(width)]
    for column in range(1, width):
        curve[column] = max(curve[column], curve[column - 1])
    if curve[-1] - curve[0] < 1.0:
        raise ValueError("Channel %d has no left-right gradient." % channel)
    return curve


def value_to_degrees(signed, curve, degrees_per_value):
    """曲線の範囲内は位置から角度へ、範囲外は勾配全体の平均の傾きで真横より外へ延ばす（最大で真後ろ）。"""
    if signed < curve[0]:
        degrees = -90.0 - (curve[0] - signed) * degrees_per_value
    elif signed > curve[-1]:
        degrees = 90.0 + (signed - curve[-1]) * degrees_per_value
    else:
        width = len(curve)
        index = min(max(bisect.bisect_left(curve, signed), 1), width - 1)
        low, high = curve[index - 1], curve[index]
        column = index - 1 + ((signed - low) / (high - low) if high > low else 0.0)
        position = column / (width - 1) * 2.0 - 1.0
        degrees = math.degrees(math.asin(min(max(position, -1.0), 1.0)))
    return min(max(degrees, -180.0), 180.0)


def smooth_base(angles):
    """鼻・口・頬の形を含まない、なだらかな向きの図。区画ごとの中央値をさらに中央値でならし、双線形で戻す。"""
    height, width = len(angles), len(angles[0])
    cells_y, cells_x = height // BASE_CELL, width // BASE_CELL
    cells = []
    for cy in range(cells_y):
        line = []
        for cx in range(cells_x):
            values = sorted(angles[y][x] for y in range(cy * BASE_CELL, (cy + 1) * BASE_CELL, 2)
                            for x in range(cx * BASE_CELL, (cx + 1) * BASE_CELL, 2))
            line.append(values[len(values) // 2])
        cells.append(line)
    half = BASE_WINDOW // 2
    filtered = []
    for cy in range(cells_y):
        line = []
        for cx in range(cells_x):
            values = sorted(cells[min(max(cy + dy, 0), cells_y - 1)][min(max(cx + dx, 0), cells_x - 1)]
                            for dy in range(-half, half + 1) for dx in range(-half, half + 1))
            line.append(values[len(values) // 2])
        filtered.append(line)
    base = []
    for y in range(height):
        fy = min(max((y + 0.5) / BASE_CELL - 0.5, 0.0), cells_y - 1.0)
        y0 = min(int(fy), cells_y - 2)
        ty = fy - y0
        line = []
        for x in range(width):
            fx = min(max((x + 0.5) / BASE_CELL - 0.5, 0.0), cells_x - 1.0)
            x0 = min(int(fx), cells_x - 2)
            tx = fx - x0
            top = filtered[y0][x0] * (1.0 - tx) + filtered[y0][x0 + 1] * tx
            bottom = filtered[y0 + 1][x0] * (1.0 - tx) + filtered[y0 + 1][x0 + 1] * tx
            line.append(top * (1.0 - ty) + bottom * ty)
        base.append(line)
    return base


def read_face_outline(height, width):
    """FBX の MAT_FaceSDF の三角形が UV1 の上で占める範囲から、行ごとの（左端, 右端）を画素で返す。"""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=MODEL)
    left = [math.inf] * height
    right = [-math.inf] * height
    for obj in bpy.data.objects:
        if obj.type != "MESH":
            continue
        mesh = obj.data
        materials = [material.name if material else "" for material in mesh.materials]
        if FACE_MATERIAL not in materials or FACE_UV_LAYER not in mesh.uv_layers:
            continue
        face_index = materials.index(FACE_MATERIAL)
        uvs = mesh.uv_layers[FACE_UV_LAYER].data
        mesh.calc_loop_triangles()
        for triangle in mesh.loop_triangles:
            if triangle.material_index != face_index:
                continue
            # 画像の行は上から下、UV の v は下から上。
            points = [(uvs[loop].uv[0] * (width - 1), (1.0 - uvs[loop].uv[1]) * (height - 1)) for loop in triangle.loops]
            for (x0, y0), (x1, y1) in ((points[0], points[1]), (points[1], points[2]), (points[2], points[0])):
                if y0 > y1:
                    x0, y0, x1, y1 = x1, y1, x0, y0
                for row in range(max(int(math.ceil(y0)), 0), min(int(math.floor(y1)), height - 1) + 1):
                    x = x0 if y1 == y0 else x0 + (x1 - x0) * (row - y0) / (y1 - y0)
                    left[row] = min(left[row], x)
                    right[row] = max(right[row], x)
    rows = [row for row in range(height) if right[row] > left[row]]
    if len(rows) < height // 2:
        raise ValueError(MODEL + ": the " + FACE_MATERIAL + " faces cover too little of the " + FACE_UV_LAYER + " UV.")
    # 顔の上下の外は最も近い行の幅を使う。
    for row in range(height):
        if right[row] <= left[row]:
            nearest = min(rows, key=lambda candidate: abs(candidate - row))
            left[row], right[row] = left[nearest], right[nearest]
    half = OUTLINE_SMOOTH_ROWS // 2
    smooth = lambda values: [sum(values[min(max(row + offset, 0), height - 1)] for offset in range(-half, half + 1)) / OUTLINE_SMOOTH_ROWS
                             for row in range(height)]
    return list(zip(smooth(left), smooth(right)))


def head_degrees(outline, width):
    """端を真横とする楕円の頭の向き（度）を画素ごとに返す。"""
    result = []
    for left, right in outline:
        center = (left + right) * 0.5
        half_width = max((right - left) * 0.5, 1.0)
        row = []
        for x in range(width):
            position = (x - center) / half_width
            # 輪郭の外は真横から 1 半幅ごとに 90° ずつ延ばす（後で ±180° に収める）。
            outside = math.copysign(max(abs(position) - 1.0, 0.0) * 90.0, position)
            row.append(math.degrees(math.asin(min(max(position, -1.0), 1.0))) + outside)
        result.append(row)
    return result


def build_channel(rows, outline, head, channel, is_increasing, is_right_light):
    """一つの通道の角度（度）を画素ごとに求める。is_increasing は値が右へ行くほど大きくなるか、
    is_right_light はこの通道が右からの光で使われるか。"""
    sign = 1 if is_increasing else -1
    curve = build_curve(rows, channel, sign)
    degrees_per_value = 180.0 / (curve[-1] - curve[0])
    values = box_blur([[float(pixel[channel]) for pixel in row] for row in rows], PRESMOOTH_RADIUS)
    angles = [[value_to_degrees(sign * value, curve, degrees_per_value) for value in row] for row in values]
    base = smooth_base(angles)
    # 元画像の勾配は捨て、なだらかな図との差（形）だけを頭の向きに足す。光の側へずれた形（反相の光点）は捨てる。
    pick = min if is_right_light else max

    def shape(y, x, deviation):
        if not outline[y][0] < x < outline[y][1]:
            return 0.0
        deviation = pick(deviation, 0.0)
        return math.copysign(max(abs(deviation) - SHAPE_FLOOR_DEGREES, 0.0), deviation)

    return [[min(max(h + shape(y, x, a - b), -180.0), 180.0) for x, (a, b, h) in enumerate(zip(row, base_row, head_row))]
            for y, (row, base_row, head_row) in enumerate(zip(angles, base, head))]


def encode(degrees):
    return int(round((degrees / 360.0 + 0.5) * 255.0))


def main():
    rows = read_png_rgb8(INPUT)
    if len(rows) <= ROW_LAST:
        raise ValueError(INPUT + " is smaller than the rows used for the mapping.")
    outline = read_face_outline(len(rows), len(rows[0]))
    head = head_degrees(outline, len(rows[0]))
    red = build_channel(rows, outline, head, 0, True, True)
    green = build_channel(rows, outline, head, 1, False, False)
    output = [[(encode(r), encode(g), 0) for r, g in zip(red_row, green_row)] for red_row, green_row in zip(red, green)]
    write_png_rgb8(OUTPUT, output)

    # 頭の向きは左右対称で、中央の列は正面（顔の中央付近の行）。
    middle = len(rows) // 2
    assert abs(head[middle][len(rows[0]) // 2]) < 5 and abs(head[middle][200] + head[middle][len(rows[0]) - 1 - 200]) < 10
    # 正面の画素は正面付近になる。
    center_row, center_column = len(rows) // 2, len(rows[0]) // 2
    assert abs(red[center_row][center_column]) < 25 and abs(green[center_row][center_column]) < 25
    # 鼻影は光と反対側で真横より外（光の側から来る限り暗い）。
    assert red[NOSE_ROW][NOSE_LEFT_COLUMN] < -90 and green[NOSE_ROW][NOSE_RIGHT_COLUMN] > 90
    # 光の側の菱形は周りの肌と同じ向きで、陰影の中に光点として残らない。
    for angles, column in ((red, NOSE_RIGHT_COLUMN), (green, NOSE_LEFT_COLUMN)):
        around = sorted(angles[NOSE_ROW][column + offset] for offset in (-60, -50, 50, 60))
        assert abs(angles[NOSE_ROW][column] - (around[1] + around[2]) / 2) < 15, (column, angles[NOSE_ROW][column], around)
    print("wrote", os.path.normpath(OUTPUT))
    print("face outline (row: left, right):", [(row, round(outline[row][0]), round(outline[row][1])) for row in range(0, len(rows), 128)])


main()
