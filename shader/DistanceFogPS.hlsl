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
};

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

// 不透明物の深度から鏡頭までの距離を求め、背景色へ混ぜる。何も描かれていない空（深度 1）は変えない。
float4 main(float4 position : SV_Position) : SV_Target
{
    int3 pixel = int3(position.xy, 0);
    float4 color = SceneTexture.Load(pixel);
    float depth = DepthTexture.Load(pixel);
    if (depth >= 1.0f)
    {
        return color;
    }
    float width, height;
    DepthTexture.GetDimensions(width, height);
    float2 uv = position.xy / float2(width, height);
    float4 world = mul(float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, depth, 1.0f), InverseViewProjection);
    float distanceToCamera = distance(world.xyz / world.w, CameraPosition);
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
