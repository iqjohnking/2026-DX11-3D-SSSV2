/// @file
/// @brief 陰影貼圖の一段を、光源からの距離の灰色で表示する。近いほど暗い。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2DArray<float> ShadowMap : register(t0);

cbuffer ShadowMapViewBuffer : register(b10)
{
    float Cascade;
    float DepthRange;
    float MaxDistance;
    float OutputSize;
};

// 正射影なので深度は距離に比例する。0..1 を奥行き（m）へ戻して灰色にする。
float4 main(float4 position : SV_Position) : SV_Target
{
    uint width, height, slices;
    ShadowMap.GetDimensions(width, height, slices);
    int2 pixel = int2(position.xy * (float)width / OutputSize);
    float depth = ShadowMap.Load(int4(pixel, (int)Cascade, 0));
    // 何も描かれていない画素（清空値 1）はカメラ深度表示と同じ青で示す。
    if (depth >= 1.0f)
    {
        return float4(0.1f, 0.2f, 0.45f, 1.0f);
    }
    float value = saturate(depth * DepthRange / MaxDistance);
    return float4(value, value, value, 1.0f);
}

/// @endcond
