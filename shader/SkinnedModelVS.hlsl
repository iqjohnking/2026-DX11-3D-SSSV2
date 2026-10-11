#include "SkinningConstants.hlsli"

cbuffer WorldViewProjection : register(b0)
{
    row_major float4x4 World;
    row_major float4x4 View;
    row_major float4x4 Projection;
};
cbuffer Bones : register(b2)
{
    row_major float4x4 BoneMatrices[SKINNING_MAX_BONES];
};
struct VertexInput
{
    float3 Position : POSITION;
    float3 Normal : NORMAL;
    float3 Tangent : TANGENT;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
    float2 Uv1 : TEXCOORD1;
    uint4 BoneIndices : BLENDINDICES;
    float4 BoneWeights : BLENDWEIGHT;
};
struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 Uv : TEXCOORD0;
};
PixelInput main(VertexInput input)
{
    float4 position = 0.0f;
    float totalWeight = 0.0f;
    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        if (input.BoneWeights[i] > 0.0f && input.BoneIndices[i] < SKINNING_MAX_BONES)
        {
            position += mul(float4(input.Position, 1.0f), BoneMatrices[input.BoneIndices[i]]) * input.BoneWeights[i];
            totalWeight += input.BoneWeights[i];
        }
    }
    if (totalWeight <= 0.0f) position = float4(input.Position, 1.0f);
    PixelInput output;
    output.Position = mul(mul(mul(position, World), View), Projection);
    output.Color = input.Color;
    output.Uv = input.Uv;
    return output;
}
