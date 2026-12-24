/// @file
/// @brief 小地図の一枚を描く。地図の塗り、視野の扇、枠、主役の印を画素ごとに重ねる。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
// R は歩ける床、G は壁、B は砂地。上端がワールドの +Z 側。
Texture2D StageMap : register(t1);
SamplerState LinearClamp : register(s0);

// MinimapUI.cpp の MinimapBuffer と同じ並び。色は表示用の sRGB 値のまま混ぜ、変換せずに出す。
cbuffer MinimapBuffer : register(b10)
{
    float2 MapMin;
    float2 MapSize;
    float2 PlayerPosition;
    float2 PlayerForward;
    float2 ViewForward;
    float ViewHalfAngle;
    float WorldRadius;
    float Size;       // 基準解像度での一辺のピクセル数。
    float Scale;      // 基準解像度から実際の画面への倍率。
    float ViewLength; // 扇が消えるまでの実際の距離。
    float PlayerSize; // 主役の印の中心から先端まで。基準解像度のピクセル。
    float4 FloorColor;
    float4 SandColor;
    float4 BlockedColor;
    float4 WallColor;
    float4 LineColor;
    float4 ViewColor;
    float4 FrameColor;
    float4 PlayerColor;
};

struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
};

float Hash(float2 cell)
{
    float3 value = frac(float3(cell.xyx) * 0.1031f);
    value += dot(value, value.yzx + 33.33f);
    return frac((value.x + value.y) * value.z);
}

// 滑らかにつないだ乱数。-1〜1。
float Noise(float2 position)
{
    float2 cell = floor(position);
    float2 t = position - cell;
    t = t * t * (3.0f - 2.0f * t);
    float bottom = lerp(Hash(cell), Hash(cell + float2(1.0f, 0.0f)), t.x);
    float top = lerp(Hash(cell + float2(0.0f, 1.0f)), Hash(cell + float2(1.0f, 1.0f)), t.x);
    return lerp(bottom, top, t.y) * 2.0f - 1.0f;
}

// 地図の印を周りと混ぜて読む。範囲の外は境界の外なので、何もない暗い場所にする。
float3 SampleMarks(float2 world)
{
    // 絵の具の縁に見えるにじみの幅（メートル）。
    static const float kBlur = 0.25f;
    float3 sum = 0.0f;
    [unroll] for (int z = -1; z <= 1; ++z)
    {
        [unroll] for (int x = -1; x <= 1; ++x)
        {
            float2 uv = (world + float2(x, z) * kBlur - MapMin) / MapSize;
            float isInside = all(uv >= 0.0f) && all(uv <= 1.0f) ? 1.0f : 0.0f;
            float weight = (2.0f - abs(x)) * (2.0f - abs(z)) / 16.0f;
            sum += StageMap.SampleLevel(LinearClamp, float2(uv.x, 1.0f - uv.y), 0.0f).rgb * isInside * weight;
        }
    }
    return sum;
}

// 印の境目に沿った線。halfWidth は画面のピクセル。
float EdgeLine(float mark, float halfWidth)
{
    float distance = abs(mark - 0.5f) / max(fwidth(mark), 1.0e-3f);
    return saturate(halfWidth + 0.5f - distance);
}

// 不透明度を持つ色を、下の絵へ重ねる。
float4 Over(float4 below, float3 color, float opacity)
{
    float alpha = opacity + below.a * (1.0f - opacity);
    float3 rgb = (color * opacity + below.rgb * below.a * (1.0f - opacity)) / max(alpha, 1.0e-4f);
    return float4(rgb, alpha);
}

float4 main(PixelInput input) : SV_TARGET
{
    float metersPerPixel = WorldRadius * 2.0f / (Size * Scale);
    float2 fromPlayer = float2(input.Uv.x - 0.5f, 0.5f - input.Uv.y) * WorldRadius * 2.0f;
    float2 world = PlayerPosition + fromPlayer;

    // 紙と絵の具のむら。地図と一緒に流れるよう、ワールドの位置から作る。
    float grain = Noise(world * 0.45f) * 0.35f + Noise(world * 1.3f + 17.0f) * 0.2f;
    float3 marks = SampleMarks(world);
    float walkable = saturate((marks.r - 0.5f + grain * 0.12f) * 3.2f + 0.5f);
    float wall = saturate(marks.g * (0.8f + grain * 0.4f)) * WallColor.a;

    // ----- 入れない場所：計器の点と、壁の斜線 -----
    float3 blocked = BlockedColor.rgb * (1.1f + grain * 0.25f);
    blocked = lerp(blocked, WallColor.rgb, wall);
    float2 toDot = (frac(world / 1.75f) - 0.5f) * 1.75f / metersPerPixel;
    float dots = saturate(0.7f * Scale + 0.5f - length(toDot));
    blocked = lerp(blocked, FrameColor.rgb, dots * (1.0f - marks.g) * 0.16f);
    float stripe = abs(frac((world.x - world.y) / 1.9f) - 0.5f) * 1.9f * 0.7071f / metersPerPixel;
    float hatch = saturate(0.45f * Scale + 0.5f - stripe);
    blocked = lerp(blocked, FrameColor.rgb, hatch * marks.g * 0.13f);

    // ----- 歩ける場所：水彩の塗りと、縁にたまる絵の具 -----
    float3 ground = lerp(FloorColor.rgb, SandColor.rgb, saturate(marks.b * SandColor.a + grain * 0.35f));
    float pooling = saturate(1.0f - abs(walkable - 0.62f) * 3.0f);
    ground = lerp(ground, SandColor.rgb * 0.9f, pooling * 0.35f);
    float3 seamColor = lerp(SandColor.rgb, LineColor.rgb, 0.4f);
    ground = lerp(ground, seamColor, EdgeLine(marks.b, 0.5f * Scale) * 0.5f);

    float3 color = lerp(blocked, ground, walkable);
    color = lerp(color, LineColor.rgb, EdgeLine(marks.r, 0.5f * Scale) * LineColor.a * saturate(0.8f + grain));

    // ----- 視野の扇 -----
    float2 viewSide = float2(ViewForward.y, -ViewForward.x);
    float2 inView = float2(abs(dot(fromPlayer, viewSide)), dot(fromPlayer, ViewForward));
    float toSide = inView.y * sin(ViewHalfAngle) - inView.x * cos(ViewHalfAngle);
    float fade = pow(saturate(1.0f - length(fromPlayer) / ViewLength), 0.9f);
    color = lerp(color, ViewColor.rgb, saturate(toSide / metersPerPixel + 0.5f) * fade * ViewColor.a);

    // ----- 紙の端：枠の手前でかすれて消える -----
    float2 corner = min(input.Uv, 1.0f - input.Uv) * Size;
    float edge = min(corner.x, corner.y);
    float paper = saturate((edge - 6.5f + grain * 5.0f) / 5.5f);
    float4 result = float4(saturate(color), lerp(BlockedColor.a, FloorColor.a, walkable) * paper);

    // ----- 計器の枠：二重の線と四隅の小さな四角 -----
    static const float kFramePosition = 4.5f;
    result = Over(result, LineColor.rgb, saturate((1.7f - abs(edge - kFramePosition)) * Scale + 0.5f) * 0.75f);
    result = Over(result, FrameColor.rgb, saturate((0.7f - abs(edge - kFramePosition)) * Scale + 0.5f) * FrameColor.a);
    result = Over(result, FrameColor.rgb, saturate((0.3f - abs(edge - 9.5f)) * Scale + 0.5f) * FrameColor.a * 0.5f);
    float2 fromSquare = abs(corner - kFramePosition);
    float square = max(fromSquare.x, fromSquare.y);
    result = Over(result, LineColor.rgb, saturate((4.0f - square) * Scale + 0.5f) * 0.75f);
    result = Over(result, FrameColor.rgb, saturate((3.0f - square) * Scale + 0.5f) * FrameColor.a);

    // ----- 主役の印：後ろがくぼんだ矢じり -----
    // 先端を (0, 1) とした右半分の頂点。左右対称なので横は絶対値で比べる。
    static const float2 kWing = float2(0.52f, -0.68f);
    static const float2 kNotch = float2(0.0f, -0.36f);
    float2 playerSide = float2(PlayerForward.y, -PlayerForward.x);
    float2 inArrow = float2(abs(dot(fromPlayer, playerSide)), dot(fromPlayer, PlayerForward)) / metersPerPixel / (PlayerSize * Scale);
    float2 front = normalize(kWing - float2(0.0f, 1.0f));
    float2 back = normalize(kNotch - kWing);
    float2 toTip = inArrow - float2(0.0f, 1.0f);
    float2 toWing = inArrow - kWing;
    float insideFront = front.y * toTip.x - front.x * toTip.y;
    float insideBack = back.y * toWing.x - back.x * toWing.y;
    float arrow = min(insideFront, insideBack) * PlayerSize * Scale;
    result = Over(result, FrameColor.rgb, saturate(arrow + 1.6f * Scale + 0.5f) * FrameColor.a);
    result = Over(result, PlayerColor.rgb, saturate(arrow + 0.5f) * PlayerColor.a);
    return result;
}

/// @endcond
