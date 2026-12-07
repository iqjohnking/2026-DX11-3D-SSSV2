/// @file
/// @brief 足跡マップの既存の凹みと縁を移動・減衰させ、新しい足跡を重ねる。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D<float2> Previous : register(t0);

// FootprintMap の UpdateBuffer と同じ並び。
cbuffer FootprintUpdate : register(b10)
{
    int2 Offset;
    float Decay;
    uint StampCount;
    float2 Origin;
    float TexelSize;
    float Padding;
    float4 Stamps[32];
};

// 前の画像を中心の移動分ずらして薄れさせ、新しい凹みを重ねる。R は凹み、G は縁の盛り上がり（どちらも 0〜1）。
float2 main(float4 position : SV_Position) : SV_Target
{
    int2 pixel = int2(position.xy);
    int2 source = pixel + Offset;
    uint width, height;
    Previous.GetDimensions(width, height);
    float2 value = float2(0.0f, 0.0f);
    if (all(source >= 0) && source.x < (int)width && source.y < (int)height)
    {
        value = Previous.Load(int3(source, 0)) * Decay;
    }
    float2 world = Origin + (float2(pixel) + 0.5f) * TexelSize;
    for (uint i = 0; i < StampCount; ++i)
    {
        float distanceRatio = distance(world, Stamps[i].xy) / Stamps[i].z;
        // 底が平らな凹みと、そのすぐ外側の盛り上がり。重なった所は強い方を残し、連続すると溝になる。
        float pit = 1.0f - smoothstep(0.55f, 1.0f, distanceRatio);
        float rim = smoothstep(0.8f, 1.1f, distanceRatio) * (1.0f - smoothstep(1.1f, 1.6f, distanceRatio));
        value = max(value, float2(pit, rim) * Stamps[i].w);
    }
    return value;
}

/// @endcond
