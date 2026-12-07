/// @file
/// @brief 変形済みのワールド法線を頂点ごとの線にする。デバッグ描画で使う。
/// @par エントリーポイント
/// `main`（ジオメトリシェーダー）

/// @cond HLSL_IMPLEMENTATION
#include "common.hlsl"

cbuffer NormalDebugBuffer : register(b3)
{
    float NormalLength;
    float3 NormalDebugPadding;
};

struct NormalDebugPixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR0;
};

// Toon VS と同じ変形済みワールド法線から、頂点ごとに一本の線を生成する。
[maxvertexcount(2)]
void main(point PixelInput input[1], inout LineStream<NormalDebugPixelInput> output)
{
    float lengthSquared = dot(input[0].Normal, input[0].Normal);
    if (lengthSquared < 1.0e-8f)
        return;
    float3 normal = input[0].Normal * rsqrt(lengthSquared);
    float3 start = input[0].WorldPosition + normal * 0.001f;
    float3 end = start + normal * NormalLength;

    NormalDebugPixelInput vertex;
    vertex.Position = mul(mul(float4(start, 1.0f), View), Projection);
    vertex.Color = float4(0.0f, 0.8f, 1.0f, 1.0f);
    output.Append(vertex);
    vertex.Position = mul(mul(float4(end, 1.0f), View), Projection);
    vertex.Color = float4(1.0f, 0.9f, 0.0f, 1.0f);
    output.Append(vertex);
}

/// @endcond
