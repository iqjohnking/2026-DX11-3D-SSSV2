/// @file
/// @brief 画面座標を逆行列で視線方向に戻し、キューブマップから背景色を取る。
/// @par エントリーポイント
/// `main`（ピクセルシェーダー）

/// @cond HLSL_IMPLEMENTATION
TextureCube SkyboxTexture : register(t0);
SamplerState SkyboxSampler : register(s0);

cbuffer SkyboxBuffer : register(b10)
{
    row_major float4x4 InverseViewProjection;
    float4 InverseRenderSize;
};

float4 main(float4 position : SV_Position) : SV_Target
{
    float2 uv = position.xy * InverseRenderSize.xy;
    float2 ndc = uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f);
    float3 direction = mul(float4(ndc, 0.5f, 1.0f), InverseViewProjection).xyz;
    return float4(SkyboxTexture.Sample(SkyboxSampler, direction).rgb, 1.0f);
}

/// @endcond
