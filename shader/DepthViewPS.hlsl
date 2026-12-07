/// @file
/// @brief 透視投影の深度を視線方向の距離に戻し、近い画素ほど暗く表示する。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
Texture2D<float> DepthTexture : register(t0);

cbuffer DepthViewBuffer : register(b10)
{
    float NearPlane;
    float FarPlane;
    float MaxDistance;
    float Padding;
};

// 深度は非線形で遠方が 1 付近に集まるため、鏡頭からの距離（視線方向）へ戻して灰色にする。近いほど黒い。
float4 main(float4 position : SV_Position) : SV_Target
{
    float depth = DepthTexture.Load(int3(position.xy, 0));
    // 何も書かれていない画素（空・半透明だけの所）は遠景と区別できるよう青で示す。
    if (depth >= 1.0f)
    {
        return float4(0.1f, 0.2f, 0.45f, 1.0f);
    }
    float viewZ = NearPlane * FarPlane / (FarPlane - depth * (FarPlane - NearPlane));
    float value = saturate(viewZ / MaxDistance);
    return float4(value, value, value, 1.0f);
}

/// @endcond
