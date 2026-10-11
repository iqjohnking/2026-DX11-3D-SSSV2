#ifndef TOON_COMMON_INCLUDED
#define TOON_COMMON_INCLUDED

#include "SkinningConstants.hlsli"

// V1 common.hlsl の入出力と材質。V2 の row_major 行列と GPU slot に合わせる。
struct VertexInput
{
    float3 Position : POSITION0;
    float3 Normal : NORMAL0;
    float3 Tangent : TANGENT0;
    float4 Color : COLOR0;
    float2 Uv : TEXCOORD0;
};

struct SkinnedVertexInput
{
    float3 Position : POSITION0;
    float3 Normal : NORMAL0;
    float3 Tangent : TANGENT0;
    float4 Color : COLOR0;
    float2 Uv : TEXCOORD0;
    float2 FaceUv : TEXCOORD1;
    uint4 BoneIndices : BLENDINDICES;
    float4 BoneWeights : BLENDWEIGHT;
};

struct PixelInput
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR0;
    float2 Uv : TEXCOORD0;
    float3 Normal : NORMAL0;
    float3 Tangent : TANGENT0;
    float3 WorldPosition : TEXCOORD1;
    float4 ClipPosition : TEXCOORD2;
    float2 FaceUv : TEXCOORD3;
};

struct DirectionalLightData
{
    float4 Ambient;
    float4 Diffuse;
    float4 Direction;
};

cbuffer WVP : register(b0)
{
    row_major float4x4 World;
    row_major float4x4 View;
    row_major float4x4 Projection;
};

cbuffer LightBuffer : register(b4)
{
    DirectionalLightData Light;
}

struct MaterialParameters
{
    float4 Ambient;
    float4 Diffuse;
    float4 Specular;
    float4 Emissive;
    float Shininess;
    bool TextureEnable;
    bool FaceSDFEnable;
    bool Dummy;
};

cbuffer MaterialBuffer : register(b1)
{
    MaterialParameters Material;
}

cbuffer BoneBuffer : register(b2)
{
    row_major float4x4 BoneMatrices[SKINNING_MAX_BONES];
};

// V2 には投影影のパスがない。Toon の法線明暗は維持し、未生成の Shadow Map は読まない。
float ComputeShadowVisibility(float3 worldPosition, float3 worldNormal)
{
    return 1.0f;
}

// V1 の最終出力パスに代わり、V2 の UNORM バックバッファへ sRGB 色を出す。
float4 EncodeOutputColor(float4 color)
{
    float3 linearColor = saturate(color.rgb);
    color.rgb = float3(
        linearColor.r <= 0.0031308f ? linearColor.r * 12.92f : 1.055f * pow(linearColor.r, 1.0f / 2.4f) - 0.055f,
        linearColor.g <= 0.0031308f ? linearColor.g * 12.92f : 1.055f * pow(linearColor.g, 1.0f / 2.4f) - 0.055f,
        linearColor.b <= 0.0031308f ? linearColor.b * 12.92f : 1.055f * pow(linearColor.b, 1.0f / 2.4f) - 0.055f);
    return color;
}

#endif
