/// @file
/// @brief 不透明物の深度から距離霧を計算し、低空の沙塵を重ねる。空には沙塵だけを適用する。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D SceneTexture : register(t0);
Texture2D<float> DepthTexture : register(t1);

cbuffer DistanceFogBuffer : register(b10)
{
    row_major float4x4 InverseViewProjection;
    float3 CameraPosition;
    float FogStart;
    float3 FogColor;
    float FogEnd;
    float FogStrength;
    float DustStrength;
    float DustScale;
    float Padding0;
    float2 DustOffset;
    float2 Padding1;
    float3 VeilColor;
    float VeilStrength;
    float VeilHeight;
    float VeilStart;
    float VeilStreakScale;
    float VeilTravel;
    float2 VeilWindDirection;
    float2 Padding2;
};

// 空の画素は、紗幕をこの距離まで積む。地平線の手前で空の下側が柔らかく霞む。
static const float kVeilSkyDistance = 150.0f;
// 地面の高さで 1 単位進むごとの紗幕の濃さ。Height と合わせて層全体の厚みを決める。
static const float kVeilDensity = 0.03f;

// 雑音の格子をこの数で繰り返す（DistanceFogSettings::kDustNoisePeriod と同じ）。流れた量を巻き戻しても模様が飛ばない。
static const float kDustPeriod = 64.0f;

float DustHash(float2 cell)
{
    cell -= kDustPeriod * floor(cell / kDustPeriod);
    return frac(sin(dot(cell, float2(127.1f, 311.7f))) * 43758.5453f);
}

float DustNoise(float2 position)
{
    float2 cell = floor(position);
    float2 local = frac(position);
    float2 weight = local * local * (3.0f - 2.0f * local);
    float a = lerp(DustHash(cell), DustHash(cell + float2(1.0f, 0.0f)), weight.x);
    float b = lerp(DustHash(cell + float2(0.0f, 1.0f)), DustHash(cell + 1.0f), weight.x);
    return lerp(a, b, weight.y);
}

// 風の向きへ伸ばした筋の雑音（0〜1）。流れた距離だけ風下へずらす。
float VeilStreaks(float2 positionXZ)
{
    float2 across = float2(-VeilWindDirection.y, VeilWindDirection.x);
    float2 streak = float2((dot(positionXZ, VeilWindDirection) - VeilTravel) * VeilStreakScale,
        dot(positionXZ, across) * VeilStreakScale * 4.0f);
    return DustNoise(streak) * 0.65f + DustNoise(streak * 2.0f + 7.0f) * 0.35f;
}

// 視線上の低空の沙塵の量（0〜1）。高さで指数的に薄れる層を、カメラから rayLength まで解析的に積む。
float VeilAmount(float3 direction, float rayLength)
{
    float inverseHeight = 1.0f / VeilHeight;
    float climb = direction.y * rayLength * inverseHeight;
    float along = abs(climb) > 1.0e-4f ? (1.0f - exp(-climb)) / climb : 1.0f;
    float density = exp(-max(CameraPosition.y, 0.0f) * inverseHeight) * rayLength * along;
    float amount = 1.0f - exp(-density * kVeilDensity);
    return amount * smoothstep(VeilStart, VeilStart * 2.0f + 1.0f, rayLength);
}

// 不透明物の深度から鏡頭までの距離を求め、背景色へ混ぜる。何も描かれていない空（深度 1）には霧を掛けず、紗幕だけを掛ける。
float4 main(float4 position : SV_Position) : SV_Target
{
    int3 pixel = int3(position.xy, 0);
    float4 color = SceneTexture.Load(pixel);
    float depth = DepthTexture.Load(pixel);
    bool isSky = depth >= 1.0f;
    if (isSky && VeilStrength <= 0.0f)
    {
        return color;
    }
    float width, height;
    DepthTexture.GetDimensions(width, height);
    float2 uv = position.xy / float2(width, height);
    float4 world = mul(float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f), InverseViewProjection);
    float3 toSurface = world.xyz / world.w - CameraPosition;
    float distanceToCamera = length(toSurface);
    if (VeilStrength > 0.0f)
    {
        // 近い所と遠い所の二か所で筋を引き、前後で流れ方が違って見えるようにする。
        float3 direction = toSurface / max(distanceToCamera, 1.0e-4f);
        float rayLength = isSky ? kVeilSkyDistance : distanceToCamera;
        float nearStreaks = VeilStreaks((CameraPosition + direction * min(rayLength, 12.0f)).xz);
        float farStreaks = VeilStreaks((CameraPosition + direction * min(rayLength, 40.0f)).xz);
        float streaks = lerp(nearStreaks, farStreaks, saturate(rayLength / 40.0f));
        // 遠くは視線の向きだけで筋が決まり、縦の柱に見える。均一な濃さ（平均の 0.65）へ薄める。
        float density = lerp(0.3f + 0.7f * smoothstep(0.25f, 0.8f, streaks), 0.65f, smoothstep(20.0f, 40.0f, rayLength));
        float veil = VeilAmount(direction, rayLength) * VeilStrength * density;
        color.rgb = lerp(color.rgb, VeilColor, saturate(veil));
    }
    if (isSky)
    {
        return color;
    }
    float fog = smoothstep(FogStart, FogEnd, distanceToCamera) * FogStrength;
    if (DustStrength > 0.0f && DustScale > 0.0f)
    {
        // 地表の位置で雑音を引き、風下へずらして流す。霧のある遠景だけに見える。
        float2 dustPosition = (world.xz / world.w - DustOffset) * DustScale;
        // 二段目は 2 倍の細かさと整数のずらしで、周期を崩さずに模様を重ねる。
        float dust = DustNoise(dustPosition) * 0.65f + DustNoise(dustPosition * 2.0f + 7.0f) * 0.35f;
        fog = saturate(fog * (1.0f + DustStrength * (dust * 2.0f - 1.0f)));
    }
    color.rgb = lerp(color.rgb, FogColor, fog);
    return color;
}

/// @endcond
